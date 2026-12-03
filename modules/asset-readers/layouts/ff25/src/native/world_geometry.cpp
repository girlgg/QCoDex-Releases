#include <qcodex/localization/message.hpp>
// Retained GfxWorld records describe source geometry independently of native packed-ID publication.
#include "world_geometry.hpp"
#include "read_progress.hpp"
#include "world_source.hpp"
#include "geometry.hpp"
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
        };
        bool zone_draw(const PackageGraph &graph,
            View zone,
            std::uint32_t slot,
            Draw &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::SourceReceipt *origin = nullptr) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
            if (!graph.bytes(zone, h, operation_failure)) {
                return false;
            }
            if (h.size() != 392 && h.size() != 400) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.world-geometry.world_transient_zone_header_length_differs")};
                return false;
            }
            WorldDrawSource source;
            source.kind = "transient_zone";
            source.zone_slot = slot;
            source.zone_row = binary(h);
            if (origin) {
                std::string read_1;
                if (!io::encode_path(origin->path, read_1, operation_failure)) {
                    return false;
                }
                std::uint64_t read_2;
                if (!u64(h, 0, read_2, operation_failure)) {
                    return false;
                }
                source.external_source = WorldExternalSource{std::move(read_1), origin->input_sha256, read_2};
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View draw;
            if (!graph.subview(zone, h.size() == 400 ? 0x20 : 0x18, 56, draw, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan fields;
            if (!graph.bytes(draw, fields, operation_failure)) {
                return false;
            }
            std::uint32_t read_3;
            if (!u32(fields, 0, read_3, operation_failure)) {
                return false;
            }
            ByteSpan read_4;
            if (!array(graph, draw, 0x18, read_3, read_4, operation_failure)) {
                return false;
            }
            std::uint32_t read_5;
            if (!u32(fields, 4, read_5, operation_failure)) {
                return false;
            }
            ByteSpan read_6;
            if (!array(graph, draw, 0x20, std::size_t(read_5) * 2, read_6, operation_failure)) {
                return false;
            }
            std::uint32_t read_7;
            if (!u32(fields, 8, read_7, operation_failure)) {
                return false;
            }
            ByteSpan read_8;
            if (!array(graph, draw, 0x28, std::size_t(read_7) * 32, read_8, operation_failure)) {
                return false;
            }
            std::uint32_t read_9;
            if (!u32(fields, 0x10, read_9, operation_failure)) {
                return false;
            }
            ByteSpan read_10;
            if (!array(graph, draw, 0x30, read_9, read_10, operation_failure)) {
                return false;
            }
            operation_output = Draw{
                std::move(read_4), std::move(read_6), std::move(read_8), std::move(read_10), false, source, source};
            return true;
        }
        bool shared_draw(const PackageGraph &graph,
            View surfaces,
            std::uint32_t index,
            Draw &operation_output,
            diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan header;
            if (!graph.bytes(surfaces, header, operation_failure)) {
                return false;
            }
            std::uint32_t slots;
            if (!u32(header, 0x120, slots, operation_failure)) {
                return false;
            }
            if (index >= slots) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.world-geometry.world_shared_source_index_exceeds_its_declaration")};
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> table;
            if (!graph.resolve(surfaces, 0x130, table, operation_failure)) {
                return false;
            }
            if (!table) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message(
                        "message.world-geometry.world_shared_source_table_is_not_materialized")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View row;
            if (!graph.subview(*table, std::size_t(index) * 40, 40, row, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
            if (!graph.bytes(row, h, operation_failure)) {
                return false;
            }
            std::uint32_t read_1;
            if (!u32(h, 0xc, read_1, operation_failure)) {
                return false;
            }
            if (std::bit_cast<std::int32_t>(read_1) >= 0) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.world-geometry.external_shared_world_buffer_has_no_complete_resource_key_routing")};
                return false;
            }

            std::uint32_t read_2;
            if (!u32(h, 8, read_2, operation_failure)) {
                return false;
            }
            ByteSpan blob;
            if (!array(graph, row, 0, read_2, blob, operation_failure)) {
                return false;
            }
            std::uint32_t read_3;
            if (!u32(h, 0x1c, read_3, operation_failure)) {
                return false;
            }
            const auto lookup = std::size_t(read_3) * 2;
            std::uint32_t read_4;
            if (!u32(h, 0x18, read_4, operation_failure)) {
                return false;
            }
            const auto vertices = std::size_t(read_4);
            const auto vertex_start = (lookup + 15) & ~std::size_t(15);
            const auto table_start = vertex_start + ((vertices + 15) & ~std::size_t(15));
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
            operation_output =
                Draw{std::move(read_5), std::move(read_6), blob.subspan(table_start), {}, true, source, source};
            return true;
        }
        bool world_vertex_inputs(ByteSpan row,
            ByteSpan ugb,
            ByteSpan bounds,
            ByteSpan buffer,
            std::size_t vertices,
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
            if (!u32(ugb, 0x1c, layers, operation_failure)) {
                return false;
            }
            std::uint32_t source_vertices;
            if (!u32(ugb, 0x20, source_vertices, operation_failure)) {
                return false;
            }
            std::uint32_t uv_offset;
            if (!u32(ugb, 0x38, uv_offset, operation_failure)) {
                return false;
            }
            std::uint32_t colour_offset;
            if (!u32(ugb, 0x34, colour_offset, operation_failure)) {
                return false;
            }
            std::vector<WorldWordChannel> frames;
            for (std::size_t frame = 0; frame < 3; ++frame) {
                std::uint32_t offset;
                if (!u32(ugb, 0x44 + frame * 4, offset, operation_failure)) {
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
            if (!u32(ugb, 0x2c, read_2, operation_failure)) {
                return false;
            }
            WorldWordChannel read_3;
            if (!packed(read_2, read_3, operation_failure)) {
                return false;
            }
            // MP VS8B3BF0 / SP VS1AB1CB 的 UGB +84 为每顶点一组位移半字。
            std::uint32_t displacement_offset;
            if (!u32(ugb, 0x54, displacement_offset, operation_failure)) {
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
            const Draw &draw,
            std::uint32_t surface_index,
            std::uint32_t material,
            std::uint32_t zone,
            std::optional<asset::MeshData> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::uint16_t read_1;
            if (!u16(row, 0x18, read_1, operation_failure)) {
                return false;
            }
            const auto vertices = std::size_t(read_1);
            std::uint16_t read_2;
            if (!u16(row, 0x14, read_2, operation_failure)) {
                return false;
            }
            const auto faces = std::size_t(read_2);
            std::uint16_t read_3;
            if (!u16(row, 0x16, read_3, operation_failure)) {
                return false;
            }
            const auto count = std::size_t(read_3);
            if (!vertices || !faces || !count) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.world-geometry.world_surface_is_empty")};
                return false;
            }
            std::uint32_t read_4;
            if (!u32(row, 8, read_4, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan tables;
            if (!range(draw.tables, std::size_t(read_4) * 32, count * 32, tables, operation_failure)) {
                return false;
            }
            std::uint32_t read_5;
            if (!u32(row, 4, read_5, operation_failure)) {
                return false;
            }
            const auto lookup_base = std::size_t(read_5) * 2;
            std::uint32_t read_6;
            if (!u32(row, 0x24, read_6, operation_failure)) {
                return false;
            }
            const auto packed_base = std::size_t(read_6);
            std::uint32_t read_7;
            if (!u32(ugb, 0x40, read_7, operation_failure)) {
                return false;
            }
            const auto packed_source = std::size_t(read_7);
            std::uint32_t read_8;
            if (!u32(ugb, 0x24, read_8, operation_failure)) {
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
                const auto table = tables.subspan(n * 32, 32);
                std::uint32_t fw;
                if (!u32(table, 16, fw, operation_failure)) {
                    return false;
                }
                std::uint32_t lw;
                if (!u32(table, 20, lw, operation_failure)) {
                    return false;
                }
                const auto face_count = std::size_t((fw >> 24) + 1);
                const auto lookup_count = std::size_t((lw >> 24) + 1);
                if ((fw & 0xffffff) != declared_faces || (lw & 0xffffff) != declared_lookup ||
                    declared_faces + face_count > faces) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_surface_index_declarations_are_not_contiguous")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan lookup;
                if (!range(
                        draw.lookup, lookup_base + declared_lookup * 2, lookup_count * 2, lookup, operation_failure)) {
                    return false;
                }
                for (std::size_t at = 0; at < lookup.size(); at += 2) {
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
                if (!u32(table, 28, read_11, operation_failure)) {
                    return false;
                }
                bool condition_read_12 = static_cast<bool>(read_11 == 16);
                if (condition_read_12) {
                    condition_read_12 = static_cast<bool>(lookup_count == face_count * 3);
                }
                if (condition_read_12) {
                    const auto width = std::size_t(std::bit_width(lookup_count - 1));
                    const auto required = (face_count * width * 3 + 31) / 32 * 4;
                    std::uint32_t read_10;
                    if (!u32(table, 24, read_10, operation_failure)) {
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

                const auto table = tables.subspan(n * 32, 32);
                std::uint32_t fw;
                if (!u32(table, 16, fw, operation_failure)) {
                    return false;
                }
                std::uint32_t lw;
                if (!u32(table, 20, lw, operation_failure)) {
                    return false;
                }
                const auto face_count = std::size_t((fw >> 24) + 1);
                const auto lookup_count = std::size_t((lw >> 24) + 1);
                bool condition_read_16 = static_cast<bool>((fw & 0xffffff) != mesh.triangles.size());
                if (!condition_read_16) {
                    bool condition_read_15 = static_cast<bool>((lw & 0xffffff) != lookup_start);
                    if (!condition_read_15) {
                        std::uint32_t read_13;
                        if (!u32(table, 24, read_13, operation_failure)) {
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
                if (!range(draw.lookup, lookup_base + lookup_start * 2, lookup_count * 2, lookup, operation_failure)) {
                    return false;
                }
                lookup_start += lookup_count;
                const auto width = std::size_t(std::bit_width(lookup_count - 1));
                std::uint32_t read_17;
                if (!u32(table, 28, read_17, operation_failure)) {
                    return false;
                }
                const auto delta = std::size_t(read_17);
                const bool direct = delta & 16;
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
                        if (!u16(lookup, std::size_t(local[corner]) * 2, read_18, operation_failure)) {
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
            if (!u32(ugb, 0x28, read_19, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan positions;
            if (!range(draw.vertices, read_19, vertices * 8, positions, operation_failure)) {
                return false;
            }
            float read_20;
            if (!finite(ugb, 0, read_20, operation_failure)) {
                return false;
            }
            float read_21;
            if (!finite(ugb, 4, read_21, operation_failure)) {
                return false;
            }
            float read_22;
            if (!finite(ugb, 8, read_22, operation_failure)) {
                return false;
            }
            float read_23;
            if (!finite(bounds, 0, read_23, operation_failure)) {
                return false;
            }
            float read_24;
            if (!finite(bounds, 4, read_24, operation_failure)) {
                return false;
            }
            float read_25;
            if (!finite(bounds, 8, read_25, operation_failure)) {
                return false;
            }
            float read_26;
            if (!finite(bounds, 12, read_26, operation_failure)) {
                return false;
            }
            float read_27;
            if (!finite(bounds, 16, read_27, operation_failure)) {
                return false;
            }
            float read_28;
            if (!finite(bounds, 20, read_28, operation_failure)) {
                return false;
            }
            const asset::Vec3 origin = {read_20, read_21, read_22}, center = {read_23, read_24, read_25},
                              extent = {read_26, read_27, read_28};
            float scale;
            if (!finite(ugb, 0xc, scale, operation_failure)) {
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
            for (std::size_t n = 0; n < vertices; ++n) {
                std::uint64_t packed;
                if (!u64(positions, n * 8, packed, operation_failure)) {
                    return false;
                }
                asset::Vec3 p;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    p[axis] = static_cast<float>((packed >> (axis * 21)) & 0x1fffff) * scale + origin[axis];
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
            if (!world_vertex_inputs(row, ugb, bounds, draw.vertices, vertices, snapshot, operation_failure)) {
                return false;
            }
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
                mesh.uvs.emplace();
                for (const auto &value : *snapshot.uv_layers.values) {
                    mesh.uvs->push_back({std::bit_cast<float>(value[0][0]), std::bit_cast<float>(value[0][1])});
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
            if (!range(draw.lookup, lookup_base, lookup_start * 2, read_29, operation_failure)) {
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
        std::uint32_t source_slot,
        fastfile::ByteSpan &output,
        diagnostics::Failure &failure) {
        Draw draw;
        if (!shared_draw(graph, surface_table, source_slot, draw, failure)) {
            return false;
        }
        output = draw.vertices;
        return true;
    }

    bool read_world_geometry(const fastfile::PackageGraph &graph,
        fastfile::zone::View body,
        WorldGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *root,
        const WorldZoneReader &external,
        const asset::GeometryReadProgressSink &progress) {
        using namespace geometry;
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
        if (!graph.bytes(body, read_1, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::WorldSourceLayout layout_input_value;
        if (!world_source_layout(std::move(read_1).size(), layout_input_value, operation_failure)) {
            return false;
        }
        auto layout = std::move(layout_input_value);
        qcodex::asset_readers::ff25::native::fastfile::zone::View surfaces;
        if (!graph.subview(body, 0xd8, 0x180, surfaces, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
        if (!graph.bytes(surfaces, h, operation_failure)) {
            return false;
        }
        std::uint32_t read_2;
        if (!u32(h, 0, read_2, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(read_2);
        std::uint32_t read_3;
        if (!u32(h, 8, read_3, operation_failure)) {
            return false;
        }
        const auto ugb_count = std::size_t(read_3);
        std::uint32_t read_4;
        if (!u32(h, 0xc, read_4, operation_failure)) {
            return false;
        }
        const auto material_count = std::size_t(read_4);
        ByteSpan rows;
        if (!array(graph, surfaces, 0x78, count * 40, rows, operation_failure)) {
            return false;
        }
        ByteSpan bounds;
        if (!array(graph, surfaces, 0x88, count * 24, bounds, operation_failure)) {
            return false;
        }
        ByteSpan zone_ids;
        if (!array(graph, surfaces, 0x98, count * 2, zone_ids, operation_failure)) {
            return false;
        }
        ByteSpan ugb;
        if (!array(graph, surfaces, 0xc0, ugb_count * 128, ugb, operation_failure)) {
            return false;
        }
        WorldGeometry out;
        if (material_count) {
            if (diagnostics::Failure attempt_3_failure; ![&]() -> bool {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> refs;
                if (!graph.resolve(surfaces, 0xa0, refs, attempt_3_failure)) {
                    return false;
                }
                if (!refs) {
                    attempt_3_failure = diagnostics::Failure{"input_missing",
                        qcodex::localization::message(
                            "message.world-geometry.world_material_table_is_not_materialized")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!graph.subview(*refs, 0, material_count * 8, read_1, attempt_3_failure)) {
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
                        if (!graph.asset_field(*refs, n * 8, 10, read_1, attempt_2_failure)) {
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
            if (!u16(zone_ids, n * 2, zone_id, operation_failure)) {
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
        std::size_t surface_count = 0;
        for (const auto n : order) {
            surface_progress.update(surface_count++);
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::uint16_t read_5;
            if (!u16(zone_ids, n * 2, read_5, operation_failure)) {
                return false;
            }
            const auto next_zone = std::uint32_t(read_5);
            if (active_zone != next_zone) {
                zones.clear();
                external_owner.reset();
                active_zone = next_zone;
            }
            const auto row = rows.subspan(n * 40, 40);
            std::uint16_t read_6;
            if (!u16(zone_ids, n * 2, read_6, operation_failure)) {
                return false;
            }
            const auto zone = std::uint32_t(read_6);
            std::uint32_t read_7;
            if (!u32(row, 0xc, read_7, operation_failure)) {
                return false;
            }
            const auto ugb_index = std::size_t(read_7);
            std::uint16_t read_8;
            if (!u16(row, 0x20, read_8, operation_failure)) {
                return false;
            }
            const auto indices = std::uint32_t(read_8);
            std::uint32_t vertices = 0xffff;
            bool needs_zone = true;
            if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                if (ugb_index >= ugb_count) {
                    attempt_1_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_surface_ugb_index_exceeds_declaration")};
                    return false;
                }
                const auto ugb_row = ugb.subspan(ugb_index * 128, 128);
                std::uint32_t read_1;
                if (!u32(ugb_row, 0x14, read_1, attempt_1_failure)) {
                    return false;
                }
                vertices = read_1;
                needs_zone = indices == 0xffff || vertices == 0xffff;
                if (needs_zone && zone >= 2016) {
                    attempt_1_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.world-geometry.world_transient_slot_exceeds_original_array")};
                    return false;
                }
                const auto select = [&](std::uint32_t source,
                                        const Draw *&operation_output,
                                        diagnostics::Failure &operation_failure) -> bool {
                    const Cached *selected = nullptr;
                    if (source == 0xffff) {
                        const Cached *value;
                        if (!cache(zones,
                                zone,
                                [&](std::optional<Draw> &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
                            if (!graph.asset_field(body,
                                    layout.transient_slots + std::size_t(zone) * 8,
                                    42,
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
                            if (!shared_draw(graph, surfaces, source, draw, operation_failure)) {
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
                    vertex_draw->packed_source};
                std::uint32_t material;
                if (!u32(row, 0x10, material, attempt_1_failure)) {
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
                        bounds.subspan(n * 24, 24),
                        draw,
                        static_cast<std::uint32_t>(n),
                        material,
                        zone,
                        mesh,
                        attempt_1_failure,
                        stop)) {
                    return false;
                }
                if (mesh) {
                    if (coverage) {
                        coverage->units.push_back({*root,
                            "world_surface",
                            "geometry",
                            {},
                            static_cast<std::uint32_t>(n),
                            material,
                            {},
                            static_cast<std::uint32_t>(out.meshes.size()),
                            {}});
                    }
                    out.meshes.push_back(std::move(*mesh));
                    out.zones.push_back(zone);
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
                    if (!u32(row, 0x10, read_9, operation_failure)) {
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
        std::vector<std::size_t> sorted(out.meshes.size());
        std::iota(sorted.begin(), sorted.end(), 0);
        std::sort(sorted.begin(), sorted.end(), [&](auto a, auto b) {
            return out.meshes[a].surface_index < out.meshes[b].surface_index;
        });
        std::vector<asset::MeshData> ordered;
        std::vector<std::uint32_t> ordered_zones, remap(sorted.size());
        ordered.reserve(sorted.size());
        ordered_zones.reserve(sorted.size());
        for (const auto old : sorted) {
            remap[old] = static_cast<std::uint32_t>(ordered.size());
            ordered.push_back(std::move(out.meshes[old]));
            ordered_zones.push_back(out.zones[old]);
        }
        out.meshes = std::move(ordered);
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
            return !m.uvs;
        });
        if (normals || uvs) {
            out.diagnostics.push_back({"semantic_unknown",
                qcodex::localization::message(
                    "message.world-geometry.world_channels_unresolved_qtangent_surfaces_uv_surfaces", {normals, uvs})});
        }
        surface_progress.update(surface_count);
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native

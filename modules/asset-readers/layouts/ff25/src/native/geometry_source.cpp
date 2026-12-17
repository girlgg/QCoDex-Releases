#include <qcodex/localization/message.hpp>
// F0 source validation is separate from native draw command support.
#include "geometry.hpp"
#include "model_record.hpp"
#include <qcodex/crypto/sha256.hpp>

namespace qcodex::asset_readers::ff25::native::geometry {
    namespace {
        /// @brief ff25.mesh/1 兼容读取所需的固定曲面字段坐标。
        constexpr SurfaceEvidenceOffsets original_surface{.position_scale = 0x3c,
            .mayhem_indices = 0x78,
            .center = {0xc0, 0xc4, 0xc8},
            .half_size = {0xcc, 0xd0, 0xd4}};

        /**
         * @brief 对保留的 F0 页、查找表和 packed 前缀执行同一套实际三角形及顶点覆盖核验。
         * @note 调用者先核验源身份、哈希、尺寸和预览映射；普通记录和旧证据消费共用本步骤。
         */
        bool index_topology(ByteSpan h,
            const IndexEvidenceLayout &layout,
            ByteSpan tables,
            ByteSpan lookup,
            ByteSpan prefix,
            std::uint64_t buffer,
            std::uint16_t vertices,
            std::uint16_t faces,
            std::uint16_t count,
            const asset::MeshData &mesh,
            diagnostics::Failure &operation_failure) {
            std::uint32_t table_offset, lookup_offset, position_offset, packed_offset, packed_bytes;
            if (!u32(h, layout.meshlet_offset, table_offset, operation_failure) ||
                !u32(h, layout.remap_offset, lookup_offset, operation_failure) ||
                !u32(h, layout.position_offset, position_offset, operation_failure) ||
                !u32(h, layout.index_bits_offset, packed_offset, operation_failure) ||
                !u32(h, layout.index_byte_count, packed_bytes, operation_failure)) {
                return false;
            }
            const auto fits = [buffer](std::uint64_t start, std::uint64_t size) {
                return start <= buffer && size <= buffer - start;
            };
            if (!fits(table_offset, tables.size()) || !fits(lookup_offset, lookup.size()) ||
                !fits(packed_offset, packed_bytes) || std::uint64_t(lookup_offset) + lookup.size() > position_offset ||
                prefix.size() > packed_bytes || lookup.size() % 2) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.geometry-source.iw_ff25_f0_index_source", {"out_of_bounds"})};
                return false;
            }

            std::size_t face_start = 0, lookup_start = 0, packed_start = 0;
            std::vector<bool> used_vertices(vertices, false);
            for (std::size_t n = 0; n < count; ++n) {
                const auto row = tables.subspan(n * layout.meshlet.size, layout.meshlet.size);
                std::uint32_t fw;
                if (!u32(row, layout.meshlet.triangle_range, fw, operation_failure)) {
                    return false;
                }
                std::uint32_t lw;
                if (!u32(row, layout.meshlet.remap_range, lw, operation_failure)) {
                    return false;
                }
                const auto face_count = std::size_t((fw >> 24) + 1);
                const auto lookup_count = std::size_t((lw >> 24) + 1);
                if (face_count > 64 || lookup_count > 192) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message(
                            "message.geometry-source.iw_ff25_f0_index_source", {"primitive_page_limit"})};
                    return false;
                }
                bool condition_read_66 = static_cast<bool>((fw & 0xffffff) != face_start);
                if (!condition_read_66) {
                    bool condition_read_65 = static_cast<bool>((lw & 0xffffff) != lookup_start);
                    if (!condition_read_65) {
                        std::uint32_t read_64;
                        if (!u32(row, layout.meshlet.packed_byte_offset, read_64, operation_failure)) {
                            return false;
                        }
                        condition_read_65 = static_cast<bool>(read_64 != packed_start);
                    }
                    condition_read_66 = static_cast<bool>(condition_read_65);
                }
                if (condition_read_66) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message(
                            "message.geometry-source.iw_ff25_f0_index_source", {"non_contiguous_tables"})};
                    return false;
                }

                const auto width = std::size_t(std::bit_width(lookup_count - 1));
                std::uint32_t read_67;
                if (!u32(row, layout.meshlet.packing_selector, read_67, operation_failure)) {
                    return false;
                }
                const auto delta = std::size_t(read_67);
                const bool direct = delta == 16;
                if (width > 8 || (!direct && (delta < 1 || delta > width))) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message(
                            "message.geometry-source.iw_ff25_f0_index_source", {"unsupported_codec"})};
                    return false;
                }
                const auto face_bits = direct ? width * 3 : width + delta * 2;
                const auto required = (face_count * face_bits + 31) / 32 * 4;
                if (packed_start > prefix.size() || required > prefix.size() - packed_start ||
                    lookup_start > lookup.size() / 2 || lookup_count > lookup.size() / 2 - lookup_start) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message("message.geometry-source.iw_ff25_f0_index_source", {"out_of_bounds"})};
                    return false;
                }
                if (face_start > mesh.triangles.size() || face_count > mesh.triangles.size() - face_start) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message(
                            "message.geometry-source.iw_ff25_f0_index_source", {"actual_triangles_mismatch"})};
                    return false;
                }
                const auto packed = prefix.subspan(packed_start, required);
                const auto bits = [&](std::size_t start, std::size_t size) {
                    std::uint32_t value = 0;
                    for (std::size_t bit = 0; bit < size; ++bit) {
                        value |= std::uint32_t((packed[(start + bit) / 8] >> ((start + bit) % 8)) & 1) << bit;
                    }
                    return value;
                };
                std::vector<bool> used_local(lookup_count, false);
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
                                    localization::message(
                                        "message.geometry-source.iw_ff25_f0_index_source", {"unsupported_codec"})};
                                return false;
                            }
                            const auto magnitude = static_cast<std::int32_t>(code & (sign - 1));
                            local[corner] = first + ((code & sign) ? -magnitude : magnitude);
                        }
                    }
                    if (std::ranges::any_of(local,
                            [&](auto v) {
                        return v < 0 || std::size_t(v) >= lookup_count;
                    }) ||
                        local[0] == local[1] || local[0] == local[2] || local[1] == local[2]) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            localization::message(
                                "message.geometry-source.iw_ff25_f0_index_source", {"invalid_lookup"})};
                        return false;
                    }
                    std::array<std::uint32_t, 3> native{};
                    for (std::size_t corner = 0; corner < 3; ++corner) {
                        const auto index = std::size_t(local[corner]);
                        used_local[index] = true;
                        std::uint16_t vertex;
                        if (!u16(lookup, (lookup_start + index) * 2, vertex, operation_failure)) {
                            return false;
                        }
                        if (vertex >= vertices) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                localization::message(
                                    "message.geometry-source.iw_ff25_f0_index_source", {"invalid_lookup"})};
                            return false;
                        }
                        used_vertices[vertex] = true;
                        native[corner] = vertex;
                    }
                    if (mesh.triangles[face_start + f] !=
                        std::array<std::uint32_t, 3>{native[0], native[2], native[1]}) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            localization::message(
                                "message.geometry-source.iw_ff25_f0_index_source", {"actual_triangles_mismatch"})};
                        return false;
                    }
                }
                if (std::ranges::find(used_local, false) != used_local.end()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message("message.geometry-source.iw_ff25_f0_index_source", {"invalid_lookup"})};
                    return false;
                }
                for (auto at = face_count * face_bits; at < required * 8; ++at) {
                    if (bits(at, 1)) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            localization::message(
                                "message.geometry-source.iw_ff25_f0_index_source", {"invalid_padding"})};
                        return false;
                    }
                }
                face_start += face_count;
                lookup_start += lookup_count;
                packed_start += required;
            }
            if (face_start != faces || lookup_start != lookup.size() / 2 || packed_start != prefix.size() ||
                std::ranges::find(used_vertices, false) != used_vertices.end()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message(
                        "message.geometry-source.iw_ff25_f0_index_source", {"actual_triangles_mismatch"})};
                return false;
            }

            return true;
        }
    }
    IndexEvidenceLayout index_layout(const ModelLayouts &layouts) {
        const auto &surface = layouts.surface;
        const auto &shared = layouts.shared_buffer;
        const auto &rigid = layouts.rigid_group;
        const auto &meshlet = layouts.meshlet;
        const SurfaceEvidenceOffsets surface_offsets{.position_scale = surface.at("position_scale"),
            .mayhem_indices = surface.at("skin_offset"),
            .center = {surface.at("bounds_center_x"), surface.at("bounds_center_y"), surface.at("bounds_center_z")},
            .half_size = {
                surface.at("bounds_half_size_x"), surface.at("bounds_half_size_y"), surface.at("bounds_half_size_z")}};
        return {.surface_size = surface.size,
            .flags = surface.at("flags"),
            .vertex_count = surface.at("vertex_count"),
            .triangle_count = surface.at("triangle_count"),
            .meshlet_count = surface.at("meshlet_count"),
            .index_byte_count = surface.at("index_byte_count"),
            .position_offset = surface.at("position_offset"),
            .remap_offset = surface.at("remap_offset"),
            .meshlet_offset = surface.at("meshlet_offset"),
            .index_bits_offset = surface.at("index_bits_offset"),
            .shared_size = shared.size,
            .resident_slot = shared.at("inline_data"),
            .stream_key = shared.at("geometry_stream_key"),
            .buffer_byte_count = shared.at("buffer_byte_count"),
            .uv_offset = surface.at("uv_offset"),
            .frame_offset = surface.at("frame_offset"),
            .self_visibility_offset = surface.at("self_visibility_offset"),
            .color_offset = surface.at("vertex_color_offset"),
            .secondary_uv_offset = surface.at("secondary_attributes_offset"),
            .secondary_frame_offset = surface.at("secondary_frame_offset"),
            .normal_transform_0_offset = surface.at("normal_transform_0_offset"),
            .normal_transform_1_offset = surface.at("normal_transform_1_offset"),
            .uv_set_count = surface.at("uv_set_count"),
            .rigid_count = surface.count_at("rigid_groups"),
            .rigid = {.size = rigid.size,
                .joint = rigid.at("joint"),
                .reserved = rigid.at("reserved"),
                .vertex_start = rigid.at("vertex_start"),
                .vertex_count = rigid.at("vertex_count"),
                .triangle_start = rigid.at("triangle_start"),
                .triangle_count = rigid.at("triangle_count"),
                .meshlet_start = rigid.at("meshlet_start"),
                .meshlet_count = rigid.at("meshlet_count")},
            .meshlet = {.size = meshlet.size,
                .triangle_range = meshlet.at("triangle_range"),
                .remap_range = meshlet.at("remap_range"),
                .packed_byte_offset = meshlet.at("packed_byte_offset"),
                .packing_selector = meshlet.at("packing_selector")},
            .surface_offsets = surface_offsets == original_surface ? std::nullopt : std::optional(surface_offsets)};
    }

    const IndexEvidenceLayout &legacy_index_layout() {
        static constexpr IndexEvidenceLayout original{.surface_size = 0xf0,
            .flags = 0,
            .vertex_count = 2,
            .triangle_count = 4,
            .meshlet_count = 6,
            .index_byte_count = 8,
            .position_offset = 0x40,
            .remap_offset = 0x4c,
            .meshlet_offset = 0x50,
            .index_bits_offset = 0x54,
            .shared_size = 24,
            .resident_slot = 0,
            .stream_key = 8,
            .buffer_byte_count = 16,
            .uv_offset = 0x44,
            .frame_offset = 0x48,
            .color_offset = 0x5c,
            .secondary_uv_offset = 0x60,
            .secondary_frame_offset = 0x64,
            .normal_transform_0_offset = 0x68,
            .normal_transform_1_offset = 0x6c,
            .uv_set_count = 0xe2,
            .rigid_count = 0x0c,
            .rigid = {.size = 16,
                .joint = 0,
                .reserved = 2,
                .vertex_start = 4,
                .vertex_count = 6,
                .triangle_start = 8,
                .triangle_count = 10,
                .meshlet_start = 12,
                .meshlet_count = 14},
            .meshlet = {
                .size = 32, .triangle_range = 16, .remap_range = 20, .packed_byte_offset = 24, .packing_selector = 28}};
        return original;
    }

    const IndexEvidenceLayout &index_layout(const ParsedIndices &source) {
        return source.source_layout ? *source.source_layout : legacy_index_layout();
    }

    const IndexEvidenceLayout &index_layout(const SourceIndices &source) {
        return std::visit([](const auto &record) -> const IndexEvidenceLayout & {
            return record.source_layout ? *record.source_layout : legacy_index_layout();
        }, source);
    }

    const SurfaceEvidenceOffsets &surface_evidence_offsets(const IndexEvidenceLayout &layout) {
        return layout.surface_offsets ? *layout.surface_offsets : original_surface;
    }

    bool validate_source_indices(
        const ParsedIndices &source, const asset::MeshData &mesh, diagnostics::Failure &failure) {
        const auto invalid = [&](const char *issue) {
            failure = {
                "invalid_content", localization::message("message.geometry-source.iw_ff25_f0_index_source", {issue})};
            return false;
        };
        const ByteSpan h = source.surface_header.bytes, tables = source.table_rows.bytes,
                       lookup = source.lookup_words.bytes, prefix = source.packed_prefix.bytes;
        const auto &layout = index_layout(source);
        if (h.size() != layout.surface_size) {
            return invalid("header_invalid");
        }
        std::uint16_t vertices, faces, count;
        if (!u16(h, layout.vertex_count, vertices, failure) || !u16(h, layout.triangle_count, faces, failure) ||
            !u16(h, layout.meshlet_count, count, failure)) {
            return false;
        }
        const auto &mapping = source.preview_mapping.value;
        const auto surface = mapping ? mapping->surface_index : source.surface_index;
        const auto material = mapping ? mapping->material_slot
                                      : std::uint64_t(source.source_material_slot) + source.preview_material_base;
        if (!vertices || !faces || !count || vertices != mesh.positions.size() || faces != mesh.triangles.size() ||
            surface != mesh.surface_index || material != mesh.material_slot || !layout.meshlet.size ||
            tables.size() % layout.meshlet.size || tables.size() / layout.meshlet.size != count ||
            source.native_to_preview != std::array<std::uint32_t, 3>{0, 2, 1}) {
            return invalid("actual_triangles_mismatch");
        }
        const auto &origin = source.origin;
        const ByteSpan row = origin.shared_row.bytes;
        if (origin.identity.family.empty() || origin.identity.format_version.empty() ||
            origin.identity.adapter_revision.empty() || row.size() != layout.shared_size) {
            return invalid("source_identity_invalid");
        }
        std::uint32_t buffer;
        std::uint64_t resident, key;
        if (!u32(row, layout.buffer_byte_count, buffer, failure) ||
            !u64(row, layout.resident_slot, resident, failure) || !u64(row, layout.stream_key, key, failure)) {
            return false;
        }
        if (buffer != source.buffer_bytes || origin.lod_surface_index != source.surface_index ||
            !((origin.storage == "resident" && resident) ||
                (origin.storage == "streamed" && !resident && key && origin.stream_key == key))) {
            return invalid("source_identity_invalid");
        }
        const std::array<ByteSpan, 4> inputs{h, tables, lookup, prefix};
        const std::array<const std::string *, 4> hashes{&source.hashes.surface_header,
            &source.hashes.table_rows,
            &source.hashes.lookup_words,
            &source.hashes.packed_prefix};
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            std::string actual;
            if (!crypto::sha256(std::as_bytes(inputs[n]), actual, failure)) {
                return false;
            }
            if (actual != *hashes[n]) {
                return invalid("source_hash_mismatch");
            }
        }
        return index_topology(
            h, layout, tables, lookup, prefix, source.buffer_bytes, vertices, faces, count, mesh, failure);
    }
    bool read_mesh_snapshot(
        const asset::ProviderPayload &payload, MeshSnapshot &output, diagnostics::Failure &failure) {
        if (payload.provider_id == "native" &&
            (payload.format == "ff25.procedural_rest_mesh" || payload.format == "ff25.spline_mesh") &&
            payload.version == 1) {
            failure = {"semantic_unknown", "Native curve geometry has no prepared native frame material inputs"};
            return false;
        }
        if (payload.provider_id != "native" || payload.format != "ff25.mesh" || payload.version != 1) {
            failure = {"invalid_content", "Native mesh source payload format differs"};
            return false;
        }
        MeshSnapshot candidate;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = false,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(candidate, payload.bytes);
        if (error || error.count != payload.bytes.size()) {
            failure = {"invalid_content", "Invalid retained native mesh source payload"};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    namespace {
        bool valid_range(const ChannelProvenance &source, std::size_t stride) {
            if (!source.stream_offset) {
                return false;
            }
            const auto bytes = std::uint64_t(source.declared_vertices) * stride;
            return *source.stream_offset <= source.buffer_bytes && bytes <= source.buffer_bytes - *source.stream_offset;
        }
        template<class T>
        bool validate_channel(const NativeChannel<T> &channel,
            std::size_t vertices,
            diagnostics::Failure &failure,
            std::size_t stride = 4) {
            if (channel.state != "decoded") {
                return true;
            }
            if (!channel.provenance || !channel.values || channel.values->empty() ||
                channel.values->size() != vertices || channel.provenance->declared_vertices != vertices ||
                !valid_range(*channel.provenance, stride)) {
                failure = {"invalid_content",
                    localization::message(
                        "message.geometry-source.native_vertex_channel_length_or_source_range_is_invalid")};
                return false;
            }
            return true;
        }
        bool finite_uvs(const std::vector<asset::Vec2> &values) {
            return std::ranges::all_of(values, [](const auto &uv) {
                return std::isfinite(uv[0]) && std::isfinite(uv[1]);
            });
        }
    }
    bool validate_native_vertices(const NativeVertexInputs &inputs,
        const IndexEvidenceLayout &layout,
        std::size_t vertices,
        diagnostics::Failure &failure) {
        if (!validate_channel(inputs.packed_primary_qtangents, vertices, failure) ||
            !validate_channel(inputs.primary_uv_words, vertices, failure) ||
            !validate_channel(inputs.packed_colors, vertices, failure) ||
            !validate_channel(inputs.secondary_uvs, vertices, failure) ||
            !validate_channel(inputs.packed_secondary_normal, vertices, failure) ||
            !validate_channel(inputs.multiple_secondary_uvs, vertices, failure) ||
            !validate_channel(inputs.packed_multiple_secondary_normal, vertices, failure) ||
            !validate_channel(inputs.multiple_secondary_uv1, vertices, failure) ||
            !validate_channel(inputs.packed_multiple_secondary_normal1, vertices, failure)) {
            return false;
        }
        if (inputs.packed_self_visibility) {
            const auto &channel = *inputs.packed_self_visibility;
            if (!validate_channel(channel, vertices, failure)) {
                return false;
            }
            if (channel.state == "decoded" &&
                (channel.provenance->rule != "ff25-f0-instance-selfvis-v1" ||
                    channel.provenance->header_offset != layout.self_visibility_offset ||
                    !(channel.provenance->surface_flags & 0x20u))) {
                failure = {"invalid_content", "Native self visibility provenance is invalid"};
                return false;
            }
        }
        if (inputs.packed_positions) {
            const auto &channel = *inputs.packed_positions;
            if (!validate_channel(channel, vertices, failure, 8)) {
                return false;
            }
            if (channel.state == "decoded" &&
                (channel.provenance->rule != "ff25-f0-packed-position21-v1" ||
                    channel.provenance->header_offset != layout.position_offset)) {
                failure = {"invalid_content", "Native packed-position provenance is invalid"};
                return false;
            }
        }
        if (inputs.packed_mayhem_index_words) {
            const auto &channel = *inputs.packed_mayhem_index_words;
            if (!validate_channel(channel, vertices, failure)) {
                return false;
            }
            if (channel.state == "decoded" &&
                (channel.provenance->rule != "ff25-f0-mayhem-skinned-index-v1" ||
                    channel.provenance->header_offset != surface_evidence_offsets(layout).mayhem_indices ||
                    !(channel.provenance->surface_flags & 2) || !(channel.provenance->surface_flags & 0x300))) {
                failure = {"invalid_content", "Native MAYHEM index-word provenance is invalid"};
                return false;
            }
        }
        for (const bool uv : {false, true}) {
            const auto &channel = uv ? inputs.primary_uv_words : inputs.packed_primary_qtangents;
            if (channel.state == "absent") {
                failure = {"invalid_content",
                    localization::message(
                        "message.geometry-source.native_primary_uv_qtangent_cannot_be_declared_absent")};
                return false;
            }
            if (channel.state != "decoded") {
                continue;
            }
            const auto &source = *channel.provenance;
            if (source.rule != (uv ? "ff25-f0-primary-uv-v1" : "ff25-f0-primary-qtangent-v1") ||
                source.header_offset != (uv ? layout.uv_offset : layout.frame_offset)) {
                failure = {"invalid_content",
                    localization::message("message.geometry-source.native_primary_vertex_provenance_is_invalid")};
                return false;
            }
            if (uv) {
                for (const auto word : *channel.values) {
                    if (!std::isfinite(half(static_cast<std::uint16_t>(word))) ||
                        !std::isfinite(half(static_cast<std::uint16_t>(word >> 16)))) {
                        failure = {"invalid_content",
                            localization::message("message.geometry-source.native_primary_uv_half2_is_invalid")};
                        return false;
                    }
                }
            }
        }
        const auto stride = inputs.multiple_secondary_uv_stride;
        for (std::size_t ordinal = 0; ordinal < 2; ++ordinal) {
            const auto &uv = ordinal ? inputs.multiple_secondary_uv1 : inputs.multiple_secondary_uvs;
            if (uv.state == "absent") {
                failure = {"invalid_content",
                    localization::message("message.geometry-source.native_multiple_uv_cannot_be_declared_absent")};
                return false;
            }
            if (uv.state == "decoded") {
                const auto &source = *uv.provenance;
                bool same_source = true;
                if (ordinal) {
                    const auto &first = inputs.multiple_secondary_uvs;
                    same_source = first.state == "decoded" && first.provenance &&
                        first.provenance->surface_flags == source.surface_flags &&
                        first.provenance->stream_offset == source.stream_offset &&
                        first.provenance->declared_vertices == source.declared_vertices &&
                        first.provenance->buffer_bytes == source.buffer_bytes;
                }
                if (source.rule !=
                        (ordinal ? "ff25-f0-multiple-secondary-uv1-v1" : "ff25-f0-multiple-secondary-uv-v1") ||
                    source.header_offset != layout.secondary_uv_offset || (source.surface_flags & 0xc0) != 0x80 ||
                    stride < ordinal + 1 || stride > 3 || !same_source || !valid_range(source, 4 * stride) ||
                    !finite_uvs(*uv.values)) {
                    failure = {"invalid_content",
                        localization::message(
                            "message.geometry-source.native_multiple_uv_source_or_stride_is_invalid")};
                    return false;
                }
            }
            const auto &frame =
                ordinal ? inputs.packed_multiple_secondary_normal1 : inputs.packed_multiple_secondary_normal;
            if (frame.state == "decoded" || frame.state == "absent") {
                if (!frame.provenance) {
                    failure = {"invalid_content", "Missing native multiple frame provenance"};
                    return false;
                }
                const auto &source = *frame.provenance;
                if ((frame.state == "absent" && source.stream_offset) ||
                    source.rule !=
                        (ordinal ? "ff25-f0-multiple-secondary-normal1-v1" : "ff25-f0-multiple-secondary-normal-v1") ||
                    source.header_offset !=
                        (ordinal ? layout.normal_transform_1_offset : layout.normal_transform_0_offset) ||
                    (source.surface_flags & 0xc0) != 0x80 || (ordinal && source.declared_vertices != vertices)) {
                    failure = {"invalid_content",
                        localization::message("message.geometry-source.native_multiple_frame_provenance_is_invalid")};
                    return false;
                }
            }
        }
        const auto &normal = inputs.packed_secondary_normal;
        if (normal.state == "decoded" || normal.state == "absent") {
            if (!normal.provenance) {
                failure = {"invalid_content", "Missing native secondary frame provenance"};
                return false;
            }
            const auto &source = *normal.provenance;
            const auto flags = source.surface_flags;
            if (source.rule != "ff25-f0-secondary-normal-v1" || source.header_offset != layout.secondary_frame_offset ||
                (normal.state == "decoded" ? (!(flags & 0x40) || bool(flags & 0x88)) : bool(flags & 0xc0))) {
                failure = {"invalid_content",
                    localization::message(
                        "message.geometry-source.native_secondary_normal_frame_provenance_is_invalid")};
                return false;
            }
        }
        const auto &uv = inputs.secondary_uvs;
        if (uv.state == "decoded" && !finite_uvs(*uv.values)) {
            failure = {"invalid_content",
                localization::message("message.geometry-source.native_secondary_uv_contains_a_non_finite_value")};
            return false;
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::geometry

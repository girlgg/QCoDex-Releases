#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/io/path.hpp>
#include "world_source.hpp"
#include "fastfile/package.hpp"
#include "fastfile/zone/tables.hpp"
#include "geometry.hpp"
#include "images.hpp"
#include "model_record.hpp"
#include <bit>
#include <cmath>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native {
    std::uint16_t collision_environment_count(const FeatureRecord &layout, fastfile::ByteSpan header) {
        const auto &count = layout.child("collision_objects")->count_terms.front();
        if (count.width == 1) {
            return header[count.offset];
        }
        return fastfile::zone::decode<std::uint16_t>(header.subspan(count.offset, count.width));
    }

    const FeatureRecord *collision_map_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View collision, diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(collision, failure);
        if (!profile) {
            return nullptr;
        }
        const auto *layout = profile->features.root_for_extent(28, collision.size);
        if (!layout) {
            failure = {"unsupported_layout", "FF25 collision map has no verified source layout"};
        }
        return layout;
    }

    std::uint16_t ComMapLightTables::id(std::size_t index) const {
        const auto &record = id_layout->wire;
        return fastfile::zone::decode<std::uint16_t>(
            ids.subspan(index * record.size + record.at("id"), sizeof(std::uint16_t)));
    }

    bool read_com_map_light_tables(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        ComMapLightTables &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        const ff::LoadedZone *header_owner;
        if (!graph.origin(header, header_owner, failure)) {
            return false;
        }
        const auto map_root = [](const ff::LoadedZone &owner) {
            const auto &wire = owner.session->wire_body();
            const auto &layouts = wire.model_layouts->features.roots.at(29);
            for (const auto &variant : layouts.alternatives) {
                if (variant.changelist && variant.changelist == wire.source_changelist) {
                    return variant.record;
                }
            }
            return layouts.fallback;
        };
        const auto *root = map_root(*header_owner);
        if (!root || root->wire.size != header.size) {
            failure = {"unsupported_layout", "FF25 ComMap has no verified authored light body"};
            return false;
        }
        std::optional<ff::zone::View> body;
        const auto &body_field = *root->child("body");
        if (!graph.resolve(header, body_field.offset, body, failure)) {
            return false;
        }
        if (!body) {
            failure = {"unsupported_layout", "FF25 ComMap has no verified authored light body"};
            return false;
        }
        const ff::LoadedZone *body_owner;
        if (!graph.origin(*body, body_owner, failure)) {
            return false;
        }
        const auto *profile = body_owner->session->wire_body().model_layouts.get();
        const auto &layout = *map_root(*body_owner)->child("body");
        const auto *selected = layout.element;
        if (layout.wire_element && layout.wire_element->record->wire.size == body->size) {
            selected = layout.wire_element->record;
        }
        if (!selected || selected->wire.size != body->size) {
            failure = {"unsupported_layout", "FF25 ComMap has no verified authored light body"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(*body, fields, failure)) {
            return false;
        }
        ComMapLightTables tables;
        tables.body_layout = selected;
        const auto &primary_layout = *selected->child("light_records_0");
        const auto &secondary_layout = *selected->child("light_records_1");
        const auto &id_layout = *selected->child("light_record_ids");
        const auto &legacy = profile->features.records.at("ComMapAuthoredLightLegacy");
        const auto &current = profile->features.records.at("ComMapAuthoredLightCurrent");
        tables.row_layout = primary_layout.element;
        tables.id_layout = id_layout.element;
        tables.authored_layout = &legacy;
        const auto count =
            ff::zone::decode<std::uint32_t>(fields.subspan(primary_layout.count_offset, sizeof(std::uint32_t)));
        if (!count) {
            output = tables;
            return true;
        }
        const auto read_table = [&](const FeatureField &field, ff::ByteSpan &bytes) {
            std::optional<ff::zone::View> rows;
            if (!graph.resolve(*body, field.offset, rows, failure)) {
                return false;
            }
            if (!rows || rows->size != std::uint64_t(count) * field.stride) {
                failure = {"invalid_content", "FF25 ComMap authored light table size differs from its declared count"};
                return false;
            }
            return graph.bytes(*rows, bytes, failure);
        };
        if (!read_table(primary_layout, tables.primary) || !read_table(secondary_layout, tables.secondary) ||
            !read_table(id_layout, tables.ids)) {
            return false;
        }
        if (selected->constants.at("select_authored_layout")) {
            std::optional<std::size_t> null_index;
            for (std::size_t i = 0; i < count; ++i) {
                if (tables.id(i) != 0) {
                    continue;
                }
                if (null_index) {
                    failure = {"invalid_content", "FF25 ComMap has more than one zero light ID"};
                    return false;
                }
                null_index = i;
            }
            if (!null_index) {
                failure = {"unsupported_layout", "FF25 ComMap light layout has no authored zero record"};
                return false;
            }
            const auto stride = primary_layout.stride;
            const auto offset = *null_index * stride;
            const auto primary = tables.primary.subspan(offset, stride);
            const auto secondary = tables.secondary.subspan(offset, stride);
            // 当前 MP 04805219、083d3096 使用 +0xf3 类型及 +0xf0 profile。
            // 两代同长原表均以 ID 0 保存类型 0 和空 profile，两份表必须指向同一布局。
            const auto matches = [&](const FeatureRecord &authored) {
                const auto is_null = [&](ff::ByteSpan row) {
                    return row[authored.wire.at("type")] == authored.constants.at("null_type") &&
                        ff::zone::decode<std::uint16_t>(row.subspan(authored.wire.at("profile"),
                            sizeof(std::uint16_t))) == authored.constants.at("null_profile");
                };
                return is_null(primary) && is_null(secondary);
            };
            const bool uses_legacy = matches(legacy), uses_current = matches(current);
            if (uses_legacy == uses_current) {
                failure = {"unsupported_layout", "FF25 ComMap zero light records do not identify one authored light layout"};
                return false;
            }
            if (uses_current) {
                tables.authored_layout = &current;
                tables.current_mp = true;
            }
        }
        output = tables;
        return true;
    }

    bool read_world_reflection_probe_routes(const fastfile::PackageGraph &graph,
        fastfile::zone::View probe_table,
        const FeatureRecord &layout,
        WorldReflectionProbeRoutes &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto &routes = *layout.child("routes");
        const auto &pairs_field = *routes.element->child("pairs");
        const auto &pair_layout = pairs_field.element->wire;
        const auto candidate_bytes = routes.stride;
        const auto pair_bytes = pairs_field.stride;
        ff::ByteSpan fields;
        std::optional<ff::zone::View> candidates;
        if (!graph.bytes(probe_table, fields, failure) ||
            !graph.resolve(probe_table, routes.offset, candidates, failure)) {
            return false;
        }
        WorldReflectionProbeRoutes result;
        result.candidate_count =
            ff::zone::decode<std::uint32_t>(fields.subspan(routes.count_offset, routes.count_width));
        if (!candidates && result.candidate_count == 0) {
            output = {};
            return true;
        }
        if (!candidates || candidates->size != std::uint64_t(result.candidate_count) * candidate_bytes) {
            failure = {"invalid_content", "FF25 reflection probe candidate table differs from its declared count"};
            return false;
        }
        result.entries.reserve(result.candidate_count);
        // MP 08620e50–08620e75 / SP 084a0120–084a0145 读取首个配对，随后查询活动分区覆盖。
        for (std::uint32_t index = 0; index < result.candidate_count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ff::zone::View candidate;
            ff::ByteSpan candidate_fields;
            if (!graph.subview(*candidates, index * candidate_bytes, candidate_bytes, candidate, failure) ||
                !graph.bytes(candidate, candidate_fields, failure)) {
                return false;
            }
            const auto count = ff::zone::decode<std::uint16_t>(
                candidate_fields.subspan(pairs_field.count_offset, pairs_field.count_width));
            if (count == 0) {
                ++result.empty_count;
                continue;
            }
            std::optional<ff::zone::View> pair_view;
            if (!graph.resolve(candidate, pairs_field.offset, pair_view, failure)) {
                return false;
            }
            if (!pair_view || pair_view->size != count * pair_bytes) {
                failure = {"invalid_content", "FF25 reflection probe candidate pairs differ from their declared count"};
                return false;
            }
            ff::ByteSpan pairs;
            if (!graph.bytes(*pair_view, pairs, failure)) {
                return false;
            }
            for (std::size_t at = 0; at < pairs.size(); at += pair_bytes) {
                result.entries.push_back({index,
                    ff::zone::decode<std::uint16_t>(
                        pairs.subspan(at + pair_layout.at("partition"), sizeof(std::uint16_t))),
                    ff::zone::decode<std::uint16_t>(
                        pairs.subspan(at + pair_layout.at("descriptor"), sizeof(std::uint16_t))),
                    at == 0});
            }
        }
        output = std::move(result);
        return true;
    }

    bool read_world_probe_octahedron_addresses(const fastfile::PackageGraph &graph,
        fastfile::zone::View probe_table,
        const FeatureRecord &layout,
        std::vector<WorldProbeOctahedronAddress> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto &addresses = *layout.child("addresses");
        const auto stride = addresses.stride;
        const auto &address_layout = *addresses.element;
        ff::ByteSpan fields;
        std::optional<ff::zone::View> source;
        if (!graph.bytes(probe_table, fields, failure) ||
            !graph.resolve(probe_table, addresses.offset, source, failure)) {
            return false;
        }
        const auto count =
            ff::zone::decode<std::uint32_t>(fields.subspan(addresses.count_offset, addresses.count_width));
        if (!source && count == 0) {
            output.clear();
            return true;
        }
        if (!source || source->size != std::uint64_t(count) * stride) {
            failure = {"invalid_content", "FF25 World octahedron addresses differ from the declared probe count"};
            return false;
        }
        ff::ByteSpan rows;
        if (!graph.bytes(*source, rows, failure)) {
            return false;
        }
        std::vector<WorldProbeOctahedronAddress> result;
        result.reserve(count);
        for (std::size_t at = 0; at < rows.size(); at += stride) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = rows.subspan(at, stride);
            // MP 0862865f–086286a6 / SP 084a796f–084a79b6 分开使用图像号和分区槽。
            const auto address =
                ff::zone::decode<std::uint32_t>(row.subspan(address_layout.wire.at("address"), sizeof(std::uint32_t)));
            const auto flags =
                ff::zone::decode<std::uint16_t>(row.subspan(address_layout.wire.at("flags"), sizeof(std::uint16_t)));
            result.push_back({static_cast<std::uint16_t>(address >> address_layout.constants.at("partition_shift")),
                static_cast<std::uint16_t>(address),
                (flags & address_layout.constants.at("relighting_mask")) ==
                    address_layout.constants.at("relighting_value")});
        }
        output = std::move(result);
        return true;
    }

    bool read_world_probe_image_table(const fastfile::PackageGraph &graph,
        fastfile::zone::View probe_table,
        const FeatureRecord &layout,
        WorldProbeOctahedronTable &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        if (probe_table.size != layout.wire.size) {
            failure = {"unsupported_layout", "FF25 World probe image table has an unexpected header"};
            return false;
        }
        ff::ByteSpan fields;
        WorldProbeOctahedronTable table{};
        const auto &images = *layout.child("images");
        table.image_rows = &images;
        if (!graph.bytes(probe_table, fields, failure) ||
            !graph.resolve(probe_table, images.offset, table.rows, failure)) {
            return false;
        }
        // MP 08628670–08628686 / SP 084a7980–084a7996；原装载器 1e44160 从 +0x54 取总表长。
        table.images_per_state =
            ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("images_per_state"), sizeof(std::uint32_t)));
        table.row_count = ff::zone::decode<std::uint32_t>(fields.subspan(images.count_offset, images.count_width));
        if ((!table.rows && table.row_count != 0) ||
            (table.rows && table.rows->size != std::uint64_t(table.row_count) * images.stride) ||
            (table.row_count != 0 && table.images_per_state == 0)) {
            failure = {"invalid_content", "FF25 World probe image pointers differ from their declared range"};
            return false;
        }
        output = table;
        return true;
    }

    bool read_world_probe_octahedron_table(const fastfile::PackageGraph &graph,
        fastfile::zone::View partition_table,
        const FeatureRecord &layout,
        WorldProbeOctahedronTable &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        if (partition_table.size != layout.wire.size) {
            failure = {"unsupported_layout", "FF25 octahedron table has an unexpected partition probe header"};
            return false;
        }
        ff::ByteSpan fields;
        WorldProbeOctahedronTable table{};
        table.image_rows = layout.child("image_rows");
        if (!graph.bytes(partition_table, fields, failure) ||
            !graph.resolve(partition_table, table.image_rows->offset, table.rows, failure)) {
            return false;
        }
        table.images_per_state = ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("images_per_state"), 4));
        table.row_count = ff::zone::decode<std::uint32_t>(fields.subspan(table.image_rows->count_offset, 4));
        if ((!table.rows && table.row_count != 0) ||
            (table.rows && table.rows->size != std::uint64_t(table.row_count) * table.image_rows->stride) ||
            (table.row_count != 0 && table.images_per_state == 0)) {
            failure = {"invalid_content", "FF25 octahedron rows differ from their declared partition ranges"};
            return false;
        }
        output = table;
        return true;
    }

    bool read_world_probe_octahedron_input(const fastfile::PackageGraph &graph,
        const WorldProbeOctahedronTable &table,
        std::uint32_t image,
        std::uint32_t state,
        WorldProbeOctahedronInput &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        const auto stride = table.image_rows->stride;
        const auto &layout = *table.image_rows->element;
        const auto index = std::uint64_t(state) * table.images_per_state + image;
        if (!table.rows || image >= table.images_per_state || index >= table.row_count) {
            failure = {"invalid_content", "FF25 octahedron image or lighting state exceeds the partition table"};
            return false;
        }
        ff::zone::View row;
        ff::ByteSpan fields;
        if (!graph.subview(*table.rows, static_cast<std::size_t>(index) * stride, stride, row, failure) ||
            !graph.bytes(row, fields, failure)) {
            return false;
        }
        WorldProbeOctahedronInput result;
        // MP 086286ae / SP 084a79be 对格式零的行跳过图集拷贝。原序列化体使用 +0x0c 的高位区分驻留与流。
        result.format = fields[layout.wire.at("format")];
        if (result.format != 0) {
            const auto &resident = *layout.child("resident");
            const auto &storage = *resident.count_condition;
            result.encoded_bytes = ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("encoded_bytes"), 4));
            const auto byte_count = ff::zone::decode<std::uint32_t>(fields.subspan(resident.count_offset, 4));
            const auto flags = ff::zone::decode<std::uint32_t>(fields.subspan(storage.offset, 4));
            const bool inline_data = std::ranges::find(storage.values, flags & storage.mask) != storage.values.end();
            if (inline_data != storage.invert) {
                if (!graph.resolve(row, resident.offset, result.resident, failure)) {
                    return false;
                }
                if (!result.resident || result.resident->size != result.encoded_bytes ||
                    byte_count != result.encoded_bytes) {
                    failure = {
                        "missing_dependency", "FF25 resident octahedron payload differs from its declared bytes"};
                    return false;
                }
            } else {
                result.stream_key = std::uint64_t(flags) << 32 | byte_count;
            }
        }
        output = result;
        return true;
    }

    bool read_world_probe_octahedron_image(const fastfile::PackageGraph &graph,
        const WorldProbeOctahedronInput &input,
        const StreamReader &extract,
        asset::ImageData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        // MP 08620747–0862074e / SP 0849fa17–0849fa1e 使用 256 边长及 0x32。原图集创建声明六级。
        constexpr std::uint32_t base_edge = 256, mip_count = 6, chain_bytes = 87360;
        if (input.format != 0x32 || input.encoded_bytes != chain_bytes) {
            failure = {
                "unsupported_image_format", "FF25 reflection octahedron has an unsupported format or mip extent"};
            return false;
        }
        native::StreamData stream;
        fastfile::ByteSpan bytes;
        asset::ImageData image;
        if (input.resident) {
            const fastfile::LoadedZone *owner = nullptr;
            if (!graph.origin(*input.resident, owner, failure) || !graph.bytes(*input.resident, bytes, failure) ||
                !io::encode_path(owner->source.path, image.source, failure)) {
                return false;
            }
        } else {
            if (!input.stream_key) {
                failure = {"missing_stream", "FF25 reflection octahedron has no original stream key"};
                return false;
            }
            if (!extract(input.stream_key, input.encoded_bytes, stream, failure)) {
                return false;
            }
            bytes = stream.bytes;
            image.source = std::move(stream.source);
        }
        if (bytes.size() != chain_bytes) {
            failure = {"invalid_content", "FF25 reflection octahedron differs from its original mip range"};
            return false;
        }
        if (!crypto::sha256(std::as_bytes(bytes), image.source_sha256, failure, stop)) {
            return false;
        }
        image.internal_format = input.format;
        image.dxgi_format = 95;
        image.width = base_edge;
        image.height = base_edge;
        image.mip_count = mip_count;
        image.selected_mip = 0;
        std::vector<asset::ImageMip> mips;
        mips.reserve(mip_count);
        for (std::uint32_t level = 0; level < mip_count; ++level) {
            const auto edge = base_edge >> level;
            const auto mip = bytes.first(std::size_t(edge) * edge);
            mips.push_back({level, edge, edge, 1, 1, {mip.begin(), mip.end()}});
            bytes = bytes.subspan(mip.size());
        }
        image.set_native_mips(std::move(mips));
        output = std::move(image);
        return true;
    }

    const WorldMeshEvidenceLayout &legacy_world_mesh_evidence_layout() {
        static constexpr WorldMeshEvidenceLayout original{.surface_size = 40,
            .draw_size = 128,
            .bounds_size = 24,
            .vertex_count = 0x18,
            .face_count = 0x14,
            .meshlet_count = 0x16,
            .material_index = 0x10,
            .packed_base = 0x24,
            .index_source = 0x20,
            .meshlet_base = 8,
            .lookup_base = 4,
            .draw_vertex_count = 0x20,
            .packed_offset = 0x40,
            .packed_bytes = 0x24,
            .vertex_source = 0x14,
            .vertex_layers = 0x1c,
            .qtangents = 0x2c,
            .uv = 0x38,
            .colors = 0x34,
            .layer_frames = 0x44,
            .displacement = 0x54,
            .meshlet_stride = 32,
            .lookup_stride = 2,
            .face_word = 0x10,
            .lookup_word = 0x14,
            .table_packed_offset = 0x18,
            .packed_format = 0x1c,
            .count_shift = 24,
            .count_bias = 1,
            .first_mask = 0xffffff,
            .direct_mode = 16,
            .partition_source = 0xffff,
            .partition_count = 2016};
        return original;
    }

    const WorldMeshEvidenceLayout &world_mesh_evidence_layout(const WorldSnapshot &snapshot) {
        return snapshot.source_layout ? *snapshot.source_layout : legacy_world_mesh_evidence_layout();
    }

    WorldDrawEvidenceLayout legacy_world_draw_evidence_layout(std::string_view kind, std::size_t size) {
        if (kind == "resident_shared") {
            return {.size = 40,
                .vertices = 0x18,
                .lookups = 0x1c,
                .packed_or_buffer_bytes = 8,
                .flags = 0xc,
                .alignment = 16,
                .inline_mask = 0x80000000};
        }
        if (kind == "transient_zone" && (size == 392 || size == 400)) {
            const auto draw = size == 400 ? std::size_t{0x20} : std::size_t{0x18};
            return {.size = size,
                .vertices = draw,
                .lookups = draw + 4,
                .tables = draw + 8,
                .packed_or_buffer_bytes = draw + 0x10,
                .table_stride = 32};
        }
        return {};
    }

    namespace {
        /** @brief 原 16 B CTSkyLight 描述支持的纹理编码及固定体深度或数组层数。 */
        struct SkyTextureLayout {
            asset::ImageDimension dimension;
            std::uint32_t dxgi, format, extent, flags, block_side, block_bytes;
        };

        /** @brief 读取已核验角色的 CTSkyLight 原流对象，并按描述符冻结每张纹理。 */
        bool read_sky_texture_pair(const fastfile::PackageGraph &graph,
            fastfile::zone::View row,
            fastfile::ByteSpan row_bytes,
            const FeatureRecord &layout,
            const StreamReader &extract,
            std::array<asset::ImageData *, 2> images,
            std::uint64_t &stream_key,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            namespace ff = fastfile;
            const auto *profile = graph.model_layouts(row, failure);
            if (!profile) {
                return false;
            }
            const auto &buffer = profile->features.buffer;
            const auto &buffer_field = *layout.child("buffer");
            const auto &entry = buffer_field.buffer_inline_element->wire;
            const auto descriptor = row_bytes.subspan(buffer_field.offset, buffer.wire.size);
            const auto metadata_bytes = images.size() * entry.size;
            // MP 0b2b8cfa–0b2b8dc6 / SP 0b13260a–0b1326d6 将两个 16 B 描述扩展为运行时记录。
            const auto key = ff::zone::decode<std::uint64_t>(descriptor.subspan(buffer.wire.at("stream_key"), 8));
            const auto flags = ff::zone::decode<std::uint32_t>(descriptor.subspan(buffer.wire.at("flags"), 4));
            if (!key || (key >> 63) || (flags & buffer.mode_mask) != buffer.texture_mode ||
                buffer.inline_extent(flags) != metadata_bytes) {
                failure = {
                    "unsupported_layout", "FF25 CTSkyLight state does not declare the verified texture stream pair"};
                return false;
            }
            std::optional<ff::zone::View> table;
            if (!graph.resolve(row, buffer_field.offset + buffer.wire.at("inline_bytes"), table, failure)) {
                return false;
            }
            if (!table || table->size != metadata_bytes) {
                failure = {"invalid_content", "FF25 CTSkyLight state texture descriptors are incomplete"};
                return false;
            }
            ff::ByteSpan source;
            if (!graph.bytes(*table, source, failure)) {
                return false;
            }
            std::array<std::pair<std::size_t, std::size_t>, 2> ranges;
            std::size_t stream_bytes = 0;
            for (std::size_t slot = 0; slot < images.size(); ++slot) {
                const auto parameter = [&](std::string_view name) {
                    return static_cast<std::uint32_t>(layout.constants.at(std::format("sky_{}_{}", slot, name)));
                };
                const SkyTextureLayout texture{static_cast<asset::ImageDimension>(parameter("dimension")),
                    parameter("dxgi"),
                    parameter("format"),
                    parameter("extent"),
                    parameter("flags"),
                    parameter("block_side"),
                    parameter("block_bytes")};
                const auto desc = source.subspan(slot * entry.size, entry.size);
                const auto length = ff::zone::decode<std::uint32_t>(desc.subspan(entry.at("length"), 4));
                const auto width = ff::zone::decode<std::uint16_t>(desc.subspan(entry.at("width"), 2));
                const auto height = ff::zone::decode<std::uint16_t>(desc.subspan(entry.at("height"), 2));
                const auto extent = ff::zone::decode<std::uint16_t>(desc.subspan(entry.at("extent"), 2));
                const auto offset = ff::zone::decode<std::uint32_t>(desc.subspan(entry.at("stream_offset"), 4));
                const auto format = desc[entry.at("format")];
                // MP 0b2be24e–0b2be305 / SP 0b137b8e–0b137c45 将低位 extent 解释为体深度或数组层数。
                const bool volume = texture.dimension == asset::ImageDimension::d3;
                const std::size_t block_rows = (std::size_t(height) + texture.block_side - 1) / texture.block_side;
                const std::size_t block_columns = (std::size_t(width) + texture.block_side - 1) / texture.block_side;
                const std::size_t encoded = block_rows * block_columns * extent * texture.block_bytes;
                if (!width || !height || extent != texture.extent || desc[entry.at("flags")] != texture.flags ||
                    format != texture.format || !length || length != encoded || offset != stream_bytes ||
                    encoded > ff::zone::max_allocation - stream_bytes) {
                    failure = {"unsupported_image_format",
                        "FF25 CTSkyLight state texture differs from its verified stream layout"};
                    return false;
                }
                auto &image = *images[slot];
                image.internal_format = format;
                image.dxgi_format = texture.dxgi;
                image.width = width;
                image.height = height;
                image.depth = volume ? extent : 1;
                image.array_layers = volume ? 1 : extent;
                image.dimension = texture.dimension;
                image.mip_count = 1;
                image.selected_mip = 0;
                ranges[slot] = {offset, length};
                stream_bytes += length;
            }
            StreamData stream;
            if (!extract(key, stream_bytes, stream, failure)) {
                return false;
            }
            if (stream.bytes.size() != stream_bytes) {
                failure = {"invalid_content", "FF25 CTSkyLight stream length differs from the source descriptors"};
                return false;
            }
            for (std::size_t slot = 0; slot < images.size(); ++slot) {
                const auto [offset, length] = ranges[slot];
                const auto bytes = ff::ByteSpan(stream.bytes).subspan(offset, length);
                auto &image = *images[slot];
                image.source = stream.source;
                if (!crypto::sha256(std::as_bytes(bytes), image.source_sha256, failure, stop)) {
                    return false;
                }
                image.set_native_payload({bytes.begin(), bytes.end()});
            }
            stream_key = key;
            return true;
        }
    } // namespace

    bool read_world_sky_svd_variant(const fastfile::PackageGraph &graph,
        fastfile::zone::View row,
        const asset::AssetRef &world,
        const StreamReader &extract,
        asset::SceneSkySvdVariant &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto *profile = graph.model_layouts(row, failure);
        if (!profile) {
            return false;
        }
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return false;
        }
        const auto &layout = profile->features.records.at("WorldEnvironmentImageBufferRow");
        ff::ByteSpan row_bytes;
        if (!graph.bytes(row, row_bytes, failure)) {
            return false;
        }
        if (row_bytes.size() != layout.wire.size) {
            failure = {"invalid_content", std::format("FF25 sky SVD variant row is not {} bytes", layout.wire.size)};
            return false;
        }
        asset::SceneSkySvdVariant variant;
        if (!read_sky_texture_pair(graph,
                row,
                row_bytes,
                layout,
                extract,
                {&variant.coefficients.image, &variant.basis.image},
                variant.stream_key,
                failure,
                stop)) {
            return false;
        }
        variant.mask = ff::zone::decode<std::uint64_t>(row_bytes.subspan(layout.wire.at("selection_mask"), 8));
        variant.coefficients.source = world;
        variant.basis.source = world;
        output = std::move(variant);
        return true;
    }

    const FeatureRecord *world_shell_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View header, diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(header, failure);
        if (!profile) {
            return nullptr;
        }
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return nullptr;
        }
        const auto &shell = profile->features.records.at("WorldShell");
        if (shell.wire.size != header.size) {
            failure = {"unsupported_layout", "FF25 World wrapper differs from its source layout"};
            return nullptr;
        }
        return &shell;
    }

    bool resolve_world_body(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        std::optional<fastfile::zone::View> &output,
        diagnostics::Failure &failure) {
        const auto *shell = world_shell_layout(graph, header, failure);
        return shell && graph.resolve(header, shell->child("world")->offset, output, failure);
    }

    bool world_source_layout(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        WorldSourceLayout &output,
        diagnostics::Failure &failure) {
        const auto *layout = world_body_layout(graph, world, failure);
        if (!layout) {
            return false;
        }
        const auto &partitions = *layout->child("partitions");
        const auto &rows = *partitions.element->child("rows");
        const auto &partition = *rows.element->child("partition");
        output = {layout->child("draw"),
            layout->child("draw_inputs"),
            layout->child("reflection_probes"),
            layout->child("water_system"),
            layout->child("water_base_image"),
            layout->child("decals"),
            partitions.offset + rows.offset + partition.offset,
            *rows.fixed_count,
            rows.stride,
            partition.kind,
            layout->constants.at("expanded") != 0};
        return true;
    }

    const FeatureRecord *world_partition_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View view, diagnostics::Failure &failure) {
        std::uint32_t changelist;
        const auto *profile = graph.model_layouts(view, failure, &changelist);
        if (!profile) {
            return nullptr;
        }
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return nullptr;
        }
        const auto *record = profile->features.root_for_source(42, view.size, changelist);
        if (!record) {
            failure = {"unsupported_layout", "World transient header layout is unsupported"};
        }
        return record;
    }

    const FeatureRecord *world_surface_atlas_layout(const FeatureField &field, std::size_t extent) {
        for (const auto *record : {field.element, field.wire_element ? field.wire_element->record : nullptr}) {
            if (record && record->wire.size == extent && record->wire.fields.contains("first_world_layer")) {
                return record;
            }
        }
        return nullptr;
    }

    const FeatureRecord *world_body_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View world, diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(world, failure);
        if (!profile) {
            return nullptr;
        }
        const fastfile::LoadedZone *owner;
        if (!graph.origin(world, owner, failure)) {
            return nullptr;
        }
        for (const auto &choice : profile->features.world_body_alternatives) {
            if (choice.changelist && choice.changelist == owner->session->wire_body().source_changelist) {
                if (choice.record->wire.size != world.size) {
                    failure = {"unsupported_layout", "FF25 World body differs from its build layout"};
                    return nullptr;
                }
                return choice.record;
            }
        }
        const auto body = profile->features.world_bodies.find(world.size);
        if (body == profile->features.world_bodies.end()) {
            failure = {"unsupported_layout", "FF25 World body differs from its source layout"};
            return nullptr;
        }
        return body->second;
    }

    const FeatureRecord *world_environment_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View frame, diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(frame, failure);
        if (!profile) {
            return nullptr;
        }
        const auto &records = profile->features.records;
        for (const auto name : {"WorldEnvironment", "WorldEnvironmentExpanded"}) {
            const auto layout = records.find(name);
            if (layout != records.end() && layout->second.wire.size == frame.size) {
                return &layout->second;
            }
        }
        failure = {"unsupported_layout", "FF25 World environment has an unverified source layout"};
        return nullptr;
    }

    bool read_world_fallback_probe_regions(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        std::optional<WorldFallbackProbeRegions> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        const auto *layout = world_body_layout(graph, world, failure);
        if (!layout) {
            return false;
        }
        const auto *roots = layout->child("fallback_probe_root_bounds");
        if (!roots) {
            output.reset();
            return true;
        }
        // MP 0899dd2a–0899de51 / SP 0880f4aa–0880f5d1 按源行序复制 24 B 到运行时视区。
        const auto &rows = *layout->child("environment_rows");
        ff::ByteSpan fields;
        std::optional<ff::zone::View> table;
        if (!graph.bytes(world, fields, failure) || !graph.resolve(world, rows.offset, table, failure)) {
            return false;
        }
        const auto count = ff::zone::decode<std::int32_t>(fields.subspan(rows.count_offset, 4));
        if (count < 0 || std::uint32_t(count) > *roots->fixed_count ||
            (table && table->size != std::uint64_t(count) * rows.stride)) {
            failure = {"invalid_content", "FF25 World fallback probe view region table differs from its declared rows"};
            return false;
        }
        if (count && !table) {
            failure = {"missing_dependency", "FF25 World fallback probe view region table is unbound"};
            return false;
        }
        // MP 0899df40–0899df4c / SP 0880f6c0–0880f6cc 仅在分层装配路径应用目标索引。
        const auto destination_slot = static_cast<std::uint32_t>(layout->wire.at("fallback_probe_layered_destination"));
        const auto layered_destination = ff::zone::decode<std::int32_t>(fields.subspan(destination_slot, 4));
        // MP 0899dced / SP 0880f46d 从 World 发布视区查找未命中的原回退标志。
        const auto on_miss_slot = static_cast<std::uint32_t>(layout->wire.at("fallback_probe_first_on_miss"));
        WorldFallbackProbeRegions source{&rows,
            roots,
            destination_slot,
            on_miss_slot,
            layered_destination,
            fields[on_miss_slot] != 0,
            {},
            fields.subspan(roots->offset, std::uint32_t(count) * roots->stride)};
        if (table && !graph.bytes(*table, source.rows, failure)) {
            return false;
        }
        output = source;
        return true;
    }

    bool read_world_fallback_probes(const fastfile::PackageGraph &graph,
        fastfile::zone::View world_view,
        fastfile::zone::View frame,
        const asset::AssetRef &world,
        const StreamReader &extract,
        asset::SceneFallbackProbes &output,
        std::vector<asset::DataDiagnostic> &input_diagnostics,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto *layout = world_environment_layout(graph, frame, failure);
        if (!layout) {
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(frame, fields, failure)) {
            return false;
        }
        const auto &images = *layout->child("images_and_buffers");
        const auto &variants_field = *layout->child("probe_variants");
        const auto &states_field = *layout->child("buffers");
        const auto &state_layout = *states_field.element;
        const bool extended = state_layout.wire.fields.contains("selection_mask");
        // MP 086e055f–086e0ada / SP 08559da9–0855a327 在原行之间选择并复制半精度探针。
        asset::SceneFallbackProbes probes;
        probes.inline_probe = iw_fastfile::fallback_probe_words(
            fields.subspan(images.offset + images.element->wire.at("inline_probe")).first<58>());
        if (extended) {
            // MP 087f6a7d / SP 0866979d 核对当前光照状态的 World 上限。
            const auto limit = ff::zone::decode<std::int32_t>(fields.subspan(layout->wire.at("lighting_limit"), 4));
            if (limit < 0) {
                failure = {"invalid_content", "FF25 World lighting state limit is negative"};
                return false;
            }
            probes.lighting_state_limit = static_cast<std::uint32_t>(limit);
        }
        const auto table = [&](const FeatureField &field, ff::ByteSpan &rows, std::optional<ff::zone::View> &source) {
            const auto count = ff::zone::decode<std::int32_t>(fields.subspan(field.count_offset, 4));
            if (count < 0) {
                failure = {"invalid_content", "FF25 fallback probe table has a negative count"};
                return false;
            }
            if (count == 0) {
                return true;
            }
            if (!graph.resolve(frame, field.offset, source, failure)) {
                return false;
            }
            if (!source) {
                failure = {"missing_dependency", "FF25 fallback probe table is unbound"};
                return false;
            }
            if (source->size != std::size_t(count) * field.stride) {
                failure = {"invalid_content", "FF25 fallback probe source extent differs from its declared rows"};
                return false;
            }
            return graph.bytes(*source, rows, failure);
        };
        const auto variant_stride = variants_field.stride;
        const auto state_stride = states_field.stride;
        ff::ByteSpan variants, states;
        std::optional<ff::zone::View> variant_source, state_source;
        if (!table(variants_field, variants, variant_source) || !table(states_field, states, state_source)) {
            return false;
        }
        for (std::size_t index = 0; index < variants.size(); index += variant_stride) {
            probes.variants.push_back(iw_fastfile::fallback_probe_words(
                variants.subspan(index + variants_field.element->wire.at("probe_coefficients")).first<58>()));
        }
        for (std::size_t index = 0; index < states.size(); index += state_stride) {
            const auto row = states.subspan(index, state_stride);
            asset::SceneFallbackProbeState probe;
            probe.coefficients =
                iw_fastfile::fallback_probe_words(row.subspan(state_layout.wire.at("probe_coefficients")).first<58>());
            if (extended) {
                // MP 087beed0 / SP 0862fc20 匹配掩码，MP 086e093d / SP 0855a18d 调用 ldexp。
                probe.selection_mask =
                    ff::zone::decode<std::uint64_t>(row.subspan(state_layout.wire.at("selection_mask"), 8));
                probe.scale_exponent =
                    ff::zone::decode<std::int32_t>(row.subspan(state_layout.wire.at("scale_exponent"), 4));
                probe.sky_texture_gate = row[state_layout.wire.at("sky_texture_gate")] == 1;
                if (*probe.sky_texture_gate) {
                    // MP 087c684d / SP 0863773d 以 +0x78 启用行 +0x48 中的独立回退纹理。
                    ff::zone::View state_view;
                    if (!graph.subview(*state_source, index, state_stride, state_view, failure)) {
                        return false;
                    }
                    asset::SceneSkyFallbackTextures textures;
                    textures.source = world;
                    diagnostics::Failure texture_failure;
                    if (read_sky_texture_pair(graph,
                            state_view,
                            row,
                            state_layout,
                            extract,
                            {&textures.dc, &textures.bands},
                            textures.stream_key,
                            texture_failure,
                            stop) &&
                        textures.valid()) {
                        probe.sky_textures = std::move(textures);
                    } else {
                        if (texture_failure.code.empty()) {
                            texture_failure = {"invalid_content", "FF25 high sky fallback texture pair is invalid"};
                        }
                        if (!asset::isolatable_content_error(texture_failure.code) &&
                            texture_failure.code != "unsupported_image_format" &&
                            !texture_failure.code.starts_with("dependency_index_")) {
                            failure = std::move(texture_failure);
                            return false;
                        }
                        input_diagnostics.push_back({texture_failure.code,
                            localization::Text(std::format("FF25 high sky fallback row {}: ", index / state_stride)) +
                                texture_failure.message});
                    }
                }
            }
            probes.states.push_back(std::move(probe));
        }
        std::optional<WorldFallbackProbeRegions> regions;
        diagnostics::Failure region_failure;
        if (!read_world_fallback_probe_regions(graph, world_view, regions, region_failure)) {
            if (!asset::isolatable_content_error(region_failure.code)) {
                failure = std::move(region_failure);
                return false;
            }
            input_diagnostics.push_back({region_failure.code,
                localization::Text("FF25 root fallback probe view regions: ") + region_failure.message});
        } else if (regions && !regions->rows.empty()) {
            auto &view_regions = probes.root_view_regions.emplace();
            view_regions.first_on_miss = regions->first_on_miss;
            const auto stride = regions->table->stride;
            const auto root_stride = regions->root_table->stride;
            const auto &region_wire = regions->table->element->wire;
            const auto &root_wire = regions->root_table->element->wire;
            view_regions.rows.resize(regions->rows.size() / stride);
            for (std::size_t index = 0; index < view_regions.rows.size(); ++index) {
                const auto coarse = regions->root_bounds.subspan(index * root_stride, root_stride);
                const auto row = regions->rows.subspan(index * stride, stride);
                asset::SceneFallbackProbeRegion region;
                bool published = true;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const auto at = axis * 4;
                    const auto minimum = ff::zone::decode<float>(coarse.subspan(root_wire.at("minimum") + at, 4));
                    const auto maximum = ff::zone::decode<float>(coarse.subspan(root_wire.at("maximum") + at, 4));
                    region.center[axis] = ff::zone::decode<float>(row.subspan(region_wire.at("center") + at, 4));
                    region.half_extent[axis] =
                        ff::zone::decode<float>(row.subspan(region_wire.at("half_extent") + at, 4));
                    // MP 0899dd96–0899ddca / SP 0880f516–0880f54a 跳过粗边界退化的根行。
                    published = published && maximum > minimum;
                }
                if (published && region.valid()) {
                    view_regions.rows[index] = region;
                }
            }
        }
        output = std::move(probes);
        return true;
    }

    bool world_weather_layout(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        WorldWeatherLayout &output,
        diagnostics::Failure &failure) {
        const auto *layout = world_body_layout(graph, world, failure);
        if (!layout) {
            return false;
        }
        const auto &weather = *layout->child("weather");
        const auto *core = weather.element->child("core");
        output = core ? WorldWeatherLayout{core->element, weather.offset + core->offset}
                      : WorldWeatherLayout{weather.element, weather.offset};
        return true;
    }

    bool world_weather_rows(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        std::optional<fastfile::zone::View> &rows,
        std::uint32_t &count,
        diagnostics::Failure &failure) {
        WorldWeatherLayout weather;
        if (!world_weather_layout(graph, world, weather, failure)) {
            return false;
        }
        const auto &table = *weather.core->child("weather_rows");
        fastfile::ByteSpan fields;
        if (!graph.bytes(world, fields, failure)) {
            return false;
        }
        count = fastfile::zone::decode<std::uint32_t>(fields.subspan(weather.offset + table.count_offset, 4));
        if (count == 0) {
            return true;
        }
        if (!graph.resolve(world, weather.offset + table.offset, rows, failure)) {
            return false;
        }
        if (!rows || rows->size != std::uint64_t(count) * table.stride) {
            failure = {"invalid_content", "FF25 weather row extent differs from the authored World table"};
            return false;
        }
        return true;
    }

    bool read_world_sparse_weather_table(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        WorldWeatherSparseTable &output,
        diagnostics::Failure &failure) {
        using fastfile::zone::decode;
        WorldWeatherLayout weather;
        if (!world_weather_layout(graph, world, weather, failure)) {
            return false;
        }
        const auto &sparse = *weather.core->child("sparse");
        const auto &tiles = *sparse.element->child("tiles");
        // SP 01ddd39a / 01de3d33 将 +0xc280 交给原加载器，087fa62b..087fa73c 消费此表。
        const auto descriptor = weather.offset + sparse.offset;
        fastfile::ByteSpan fields;
        if (!graph.bytes(world, fields, failure)) {
            return false;
        }
        WorldWeatherSparseTable result;
        result.grid_offset = static_cast<std::uint32_t>(descriptor + sparse.element->wire.at("grid_selector"));
        result.count_offset = static_cast<std::uint32_t>(descriptor + tiles.count_offset);
        result.tiles_offset = static_cast<std::uint32_t>(descriptor + tiles.offset);
        result.control_offset = static_cast<std::uint32_t>(weather.offset + weather.core->wire.at("sparse_active"));
        result.grid_selector = decode<std::uint16_t>(fields.subspan(result.grid_offset, 2));
        result.count = decode<std::uint16_t>(fields.subspan(result.count_offset, 2));
        result.control_byte = fields[result.control_offset];
        result.tile_layout = tiles.element;
        result.variant_layout = tiles.element->child("variants")->element;
        result.has_scales = result.variant_layout->wire.fields.contains("scale_0");
        if (!graph.resolve(world, result.tiles_offset, result.tiles, failure)) {
            return false;
        }
        if ((result.tiles && result.tiles->size != tiles.stride * result.count) || (!result.tiles && result.count)) {
            failure = {"missing_dependency", "FF25 World sparse weather tile table differs from its declaration"};
            return false;
        }
        output = result;
        return true;
    }

    bool read_weather_tile_source(const fastfile::PackageGraph &graph,
        fastfile::zone::View tile,
        WeatherTileSource &output,
        diagnostics::Failure &failure) {
        const auto &layouts = graph.model_layouts();
        if (!layouts.feature_failure.code.empty()) {
            failure = layouts.feature_failure;
            return false;
        }
        const auto &root = layouts.features.records.at("WeatherTile");
        if (tile.size != root.wire.size) {
            failure = {"unsupported_layout", "FF25 WeatherTile root differs from its verified layout"};
            return false;
        }
        fastfile::ByteSpan bytes;
        if (!graph.bytes(tile, bytes, failure)) {
            return false;
        }
        const auto &descriptor = *root.child("descriptor");
        const auto &variants = *descriptor.element->child("variants");
        WeatherTileSource source{root.wire.at("registry_slot"),
            descriptor.offset + variants.count_offset,
            descriptor.offset + variants.offset};
        source.registry_slot = fastfile::zone::decode<std::uint16_t>(bytes.subspan(source.registry_offset, 2));
        source.count = fastfile::zone::decode<std::uint16_t>(bytes.subspan(source.count_offset, 2));
        source.variant_layout = variants.element;
        output = source;
        return true;
    }

    bool read_sparse_weather_variants(const fastfile::PackageGraph &graph,
        fastfile::zone::View owner,
        std::size_t offset,
        std::uint16_t count,
        std::size_t stride,
        std::optional<fastfile::zone::View> &output,
        diagnostics::Failure &failure) {
        std::optional<fastfile::zone::View> variants;
        if (!graph.resolve(owner, offset, variants, failure)) {
            return false;
        }
        if ((variants && variants->size != stride * count) || (!variants && count)) {
            failure = {"missing_dependency", "FF25 sparse weather variants differ from their declaration"};
            return false;
        }
        output = variants;
        return true;
    }

    namespace {
        /// @brief 按冻结的页和图层布局核验纹理维度、格式及驻留载荷范围。
        bool read_vtm_page(const fastfile::PackageGraph &graph,
            fastfile::zone::View descriptor,
            const FeatureRecord &layer,
            WorldVirtualTexturePage &output,
            diagnostics::Failure &failure) {
            namespace ff = fastfile;
            const auto *source_layout = graph.model_layouts(descriptor, failure);
            if (!source_layout) {
                return false;
            }
            if (!source_layout->feature_failure.code.empty()) {
                failure = source_layout->feature_failure;
                return false;
            }
            const auto &buffer = source_layout->features.buffer;
            const auto &wire = buffer.wire;
            const auto &layer_wire = layer.wire;
            const auto &values = layer.constants;
            ff::ByteSpan bytes;
            if (!graph.bytes(descriptor, bytes, failure)) {
                return false;
            }
            if (bytes.size() != wire.size) {
                failure = {"unsupported_layout", "FF25 vtmdata page descriptor differs from the verified layout"};
                return false;
            }
            const auto flags = ff::zone::decode<std::uint32_t>(bytes.subspan(wire.at("flags"), 4));
            if ((flags & buffer.mode_mask) != buffer.texture_mode) {
                failure = {"unsupported_layout", "FF25 vtmdata page does not use the verified texture descriptor mode"};
                return false;
            }
            WorldVirtualTexturePage page;
            std::optional<ff::zone::View> texture_rows;
            if (!graph.resolve(descriptor, wire.at("inline_bytes"), texture_rows, failure) ||
                !graph.resolve(descriptor, wire.at("external_bytes"), page.resident, failure)) {
                return false;
            }
            const auto table_bytes = buffer.inline_extent(flags);
            if (!texture_rows || texture_rows->size != table_bytes || !table_bytes || table_bytes % layer_wire.size) {
                failure = {"invalid_content", "FF25 vtmdata texture descriptor table differs from its declaration"};
                return false;
            }
            const auto stream_state = ff::zone::decode<std::int32_t>(bytes.subspan(wire.at("active"), 4));
            if (stream_state < buffer.byte_source_below) {
                const auto declared_bytes =
                    ff::zone::decode<std::uint32_t>(bytes.subspan(wire.at("serialized_size"), 4));
                if (!page.resident || page.resident->size != declared_bytes) {
                    failure = {"invalid_content", "FF25 vtmdata resident page differs from its declaration"};
                    return false;
                }
            } else {
                page.stream_key = ff::zone::decode<std::uint64_t>(bytes.subspan(wire.at("stream_key"), 8));
                if (!page.stream_key || page.resident) {
                    failure = {"invalid_content", "FF25 vtmdata streamed page lacks a distinct source key"};
                    return false;
                }
            }
            ff::ByteSpan layers;
            if (!graph.bytes(*texture_rows, layers, failure)) {
                return false;
            }
            page.layers.resize(layers.size() / layer_wire.size);
            for (std::size_t index = 0; index < page.layers.size(); ++index) {
                const auto row = layers.subspan(index * layer_wire.size, layer_wire.size);
                const auto storage = ff::zone::decode<std::uint32_t>(row.subspan(layer_wire.at("storage_size"), 4));
                const auto offset = ff::zone::decode<std::uint32_t>(row.subspan(layer_wire.at("byte_offset"), 4));
                if (!storage || offset == values.at("missing_offset")) {
                    continue;
                }
                const auto native_format = row[layer_wire.at("format")];
                const auto format = image_dxgi_format(native_format);
                const auto depth = ff::zone::decode<std::uint16_t>(row.subspan(layer_wire.at("depth"), 2));
                if (depth != values.at("verified_depth") ||
                    (row[layer_wire.at("mip_flags")] & values.at("mip_mask")) != values.at("verified_mips") ||
                    !format) {
                    failure = {"unsupported_layout", "FF25 vtmdata texture is outside the verified 2D mip layout"};
                    return false;
                }
                const auto width = ff::zone::decode<std::uint16_t>(row.subspan(layer_wire.at("width"), 2));
                const auto height = ff::zone::decode<std::uint16_t>(row.subspan(layer_wire.at("height"), 2));
                std::size_t encoded;
                if (!image::encoded_size(width, height, format, encoded, failure)) {
                    return false;
                }
                if (encoded > storage ||
                    (page.resident && std::uint64_t{offset} + storage > page.resident->size)) {
                    failure = {"invalid_content", "FF25 vtmdata texture exceeds its declared page range"};
                    return false;
                }
                page.layers[index] =
                    WorldVirtualTextureLayer{width, height, format, offset, storage, encoded, native_format};
            }
            output = std::move(page);
            return true;
        }
    }

    bool read_world_virtual_texture_sets(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        std::vector<WorldVirtualTextureSet> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto *layouts = graph.model_layouts(header, failure);
        if (!layouts) {
            return false;
        }
        if (!layouts->feature_failure.code.empty()) {
            failure = layouts->feature_failure;
            return false;
        }
        const auto &layout = *layouts->features.roots.at(119).fallback;
        const auto &sets_field = *layout.child("sets");
        const auto &set_wire = sets_field.element->wire;
        const auto &pairs_field = *sets_field.element->child("pairs");
        const auto set_stride = sets_field.stride;
        const auto pair_stride = pairs_field.stride;
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        if (root.size() != layout.wire.size) {
            failure = {"unsupported_layout", "FF25 vtmdata root differs from the verified layout"};
            return false;
        }
        const auto set_count =
            ff::zone::decode<std::uint32_t>(root.subspan(sets_field.count_offset, sets_field.count_width));
        std::optional<ff::zone::View> sets;
        if (!graph.resolve(header, sets_field.offset, sets, failure)) {
            return false;
        }
        if ((!sets && set_count) || (sets && sets->size != set_stride * std::uint64_t{set_count})) {
            failure = {"invalid_content", "FF25 vtmdata color index sets differ from their declaration"};
            return false;
        }
        std::vector<WorldVirtualTextureSet> result;
        result.reserve(set_count);
        for (std::size_t set_index = 0; set_index < set_count; ++set_index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ff::zone::View set;
            ff::ByteSpan fields;
            std::optional<ff::zone::View> pairs;
            if (!graph.subview(*sets, set_stride * set_index, set_stride, set, failure) ||
                !graph.bytes(set, fields, failure) || !graph.resolve(set, pairs_field.offset, pairs, failure)) {
                return false;
            }
            const auto pair_count =
                ff::zone::decode<std::uint32_t>(fields.subspan(pairs_field.count_offset, pairs_field.count_width));
            if ((!pairs && pair_count) || (pairs && pairs->size != pair_stride * std::uint64_t{pair_count})) {
                failure = {"invalid_content", "FF25 vtmdata descriptor pairs differ from their declaration"};
                return false;
            }
            result.push_back(
                {pair_count, pairs, {fields[set_wire.at("selector_a")], fields[set_wire.at("selector_b")]}});
        }
        output = std::move(result);
        return true;
    }

    bool read_world_virtual_texture_pair(const fastfile::PackageGraph &graph,
        const WorldVirtualTextureSet &set,
        std::uint32_t index,
        std::array<WorldVirtualTexturePage, 2> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        if (!set.pairs || index >= set.pair_count) {
            failure = {"invalid_content", "FF25 vtmdata page pair lies outside the original table"};
            return false;
        }
        const auto *layouts = graph.model_layouts(*set.pairs, failure);
        if (!layouts) {
            return false;
        }
        if (!layouts->feature_failure.code.empty()) {
            failure = layouts->feature_failure;
            return false;
        }
        const auto &pair_layout =
            *layouts->features.roots.at(119).fallback->child("sets")->element->child("pairs")->element;
        const auto pair_stride = pair_layout.wire.size;
        if (set.pairs->size != pair_stride * std::uint64_t{set.pair_count}) {
            failure = {"invalid_content", "FF25 vtmdata descriptor pairs differ from their owning layout"};
            return false;
        }
        ff::zone::View pair;
        ff::ByteSpan tokens;
        if (!graph.subview(*set.pairs, pair_stride * index, pair_stride, pair, failure) ||
            !graph.bytes(pair, tokens, failure)) {
            return false;
        }
        std::array<WorldVirtualTexturePage, 2> pages;
        constexpr std::string_view page_fields[] = {"page_a", "page_b"};
        for (std::size_t slot = 0; slot < pages.size(); ++slot) {
            const auto &field = *pair_layout.child(page_fields[slot]);
            std::optional<ff::zone::View> descriptor;
            if (!graph.resolve(pair, field.offset, descriptor, failure)) {
                return false;
            }
            if (descriptor && !read_vtm_page(graph, *descriptor, *field.buffer_inline_element, pages[slot], failure)) {
                return false;
            }
            if (!descriptor && ff::zone::decode<std::uint64_t>(tokens.subspan(field.offset, 8))) {
                failure = {"missing_dependency", "FF25 vtmdata page descriptor is unresolved"};
                return false;
            }
        }
        output = std::move(pages);
        return true;
    }

    namespace {
        /// @brief 使用已核验图层表切分驻留或本地已解压页。成功后才发布整页图像。
        bool decode_vtm_layers(fastfile::ByteSpan payload,
            std::string_view source,
            const std::vector<std::optional<WorldVirtualTextureLayer>> &layout,
            std::vector<std::optional<asset::ImageData>> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<std::optional<asset::ImageData>> images(layout.size());
            for (std::size_t index = 0; index < layout.size(); ++index) {
                if (!layout[index]) {
                    continue;
                }
                const auto &layer = *layout[index];
                if (std::uint64_t{layer.byte_offset} + layer.storage_bytes > payload.size()) {
                    failure = {"invalid_content", "FF25 vtmdata texture exceeds the decoded page extent"};
                    return false;
                }
                const auto bytes = payload.subspan(layer.byte_offset, layer.encoded_bytes);
                asset::ImageData image;
                if (!crypto::sha256(std::as_bytes(bytes), image.source_sha256, failure, stop)) {
                    return false;
                }
                image.source = source;
                image.internal_format = layer.native_format;
                image.dxgi_format = layer.dxgi_format;
                image.width = layer.width;
                image.height = layer.height;
                image.mip_count = 1;
                image.selected_mip = 0;
                image.mip_selectable = false;
                image.set_native_payload({bytes.begin(), bytes.end()});
                images[index] = std::move(image);
            }
            output = std::move(images);
            return true;
        }
    }

    bool read_world_virtual_texture_source(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        const asset::AssetRef &source,
        const StreamReader &read_stream,
        bool all_streamed_pages,
        asset::SceneVirtualTextureSource &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        ff::ByteSpan root;
        std::vector<WorldVirtualTextureSet> groups;
        if (!read_world_virtual_texture_sets(graph, header, groups, failure, stop) ||
            !graph.bytes(header, root, failure)) {
            return false;
        }
        asset::SceneVirtualTextureSource result;
        result.source = source;
        if (!groups.empty()) {
            const auto *profile = graph.model_layouts(header, failure);
            if (!profile) {
                return false;
            }
            const auto &layout = profile->features.roots.at(119).fallback->wire;
            const auto center_offset = layout.at("center_xy");
            const auto extent_offset = layout.at("half_extent_xy");
            // MP 0855E26F…0855E2D5 / SP 087B0ADF…087B0B45 由中心和半宽计算来源坐标范围。
            for (std::size_t axis = 0; axis < 2; ++axis) {
                const auto center = ff::zone::decode<float>(root.subspan(center_offset + 4 * axis, 4));
                const auto half = ff::zone::decode<float>(root.subspan(extent_offset + 4 * axis, 4));
                result.minimum[axis] = center - half;
                result.extent[axis] = 2.f * half;
            }
        }
        result.sets.reserve(groups.size());
        for (const auto &group : groups) {
            auto &set = result.sets.emplace_back();
            set.selector = group.selector;
            set.pages.resize(group.pair_count);
            for (std::uint32_t index = 0; index < group.pair_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::array<WorldVirtualTexturePage, 2> source_pair;
                if (!read_world_virtual_texture_pair(graph, group, index, source_pair, failure)) {
                    return false;
                }
                auto &slots = set.pages[index];
                for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                    const auto &input = source_pair[slot];
                    auto &page = slots[slot];
                    page.stream_key = input.stream_key;
                    if (input.resident) {
                        const ff::LoadedZone *owner;
                        ff::ByteSpan payload;
                        std::string path;
                        if (!graph.origin(*input.resident, owner, failure) ||
                            !graph.bytes(*input.resident, payload, failure) ||
                            !io::encode_path(owner->source.path, path, failure) ||
                            !decode_vtm_layers(payload, path, input.layers, page.decoded_layers, failure, stop)) {
                            return false;
                        }
                        continue;
                    }
                    if (!input.stream_key) {
                        continue;
                    }
                    std::uint64_t page_bytes = 0;
                    page.stream_layers.resize(input.layers.size());
                    for (std::size_t i = 0; i < input.layers.size(); ++i) {
                        if (const auto &layer = input.layers[i]) {
                            page.stream_layers[i] = asset::SceneVirtualTextureLayerRange{layer->width,
                                layer->height,
                                layer->dxgi_format,
                                layer->byte_offset,
                                layer->storage_bytes,
                                static_cast<std::uint32_t>(layer->encoded_bytes),
                                layer->native_format};
                            page_bytes = (std::max)(page_bytes, page.stream_layers[i]->end());
                        }
                    }
                    // 原颜色索引四叉树的首行是各组最粗一级，供缺少精细页时回退。
                    if (!read_stream || (!all_streamed_pages && index != 0)) {
                        continue;
                    }
                    if (page_bytes > std::numeric_limits<std::size_t>::max()) {
                        failure = {"resource_limit", "FF25 vtmdata page extent is not addressable"};
                        return false;
                    }
                    StreamData stream;
                    diagnostics::Failure page_failure;
                    if (read_stream(page.stream_key, static_cast<std::size_t>(page_bytes), stream, page_failure) &&
                        decode_vtm_layers(
                            stream.bytes, stream.source, input.layers, page.decoded_layers, page_failure, stop)) {
                        continue;
                    }
                    if (!asset::isolatable_content_error(page_failure.code)) {
                        failure = std::move(page_failure);
                        return false;
                    }
                    page.stream_diagnostic = asset::DataDiagnostic{page_failure.code, page_failure.message};
                }
            }
        }
        if (!result.valid()) {
            failure = {"invalid_content", "FF25 World virtual texture source or authored extent is invalid"};
            return false;
        }
        output = std::move(result);
        return true;
    }

    namespace {
        /// @brief 按原绘制生产器展开平面半轴。非零次正规输入使用有符号最小正规值。
        float terrain_decal_axis(std::uint16_t packed) {
            const std::uint32_t sign = (std::uint32_t{packed} & 0x8000u) << 16u;
            const std::uint32_t exponent = (packed >> 10u) & 0x1fu;
            const std::uint32_t mantissa = packed & 0x3ffu;
            if (!exponent) {
                return std::bit_cast<float>(sign | (mantissa ? 0x38800000u : 0u));
            }
            return std::bit_cast<float>(sign | (0x38000000u + (exponent << 23u) + (mantissa << 13u)));
        }

        template<std::size_t Count>
        std::array<std::size_t, Count> terrain_image_offsets(const iw_fastfile::RecordLayout &layout) {
            std::array<std::size_t, Count> offsets;
            for (std::size_t slot = 0; slot < offsets.size(); ++slot) {
                offsets[slot] = layout.at(std::format("image_{}", slot));
            }
            return offsets;
        }

        /// @brief 解出缓冲内紧随 0xc0 字节包头的两个实例组。两组均按 4 字节对齐，以 28 字节步进。
        bool decode_terrain_decal_region(fastfile::ByteSpan payload,
            const FeatureLayouts &layouts,
            std::size_t definition_count,
            asset::SceneTerrainDecalRegion &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            namespace wire = fastfile::zone;
            const auto &header = layouts.records.at("TerrainDecalRegion").wire;
            if (payload.size() < header.size) {
                failure = {"invalid_content", "FF25 terrain decal region header is truncated"};
                return false;
            }
            // MP 022A17D0 / SP 023888C0 跳过头部缓存指针，以每组的三个计数定位压缩实例。
            // MP 08379DE0 / SP 085BCD30 按同一组索引访问原实例。
            std::size_t cursor = header.size;
            for (std::size_t index = 0; index < output.groups.size(); ++index) {
                auto &group = output.groups[index];
                const auto prefix = index == 0 ? "planar" : "paged";
                const auto &placement_layout =
                    layouts.records.at(index == 0 ? "TerrainDecalPlanar" : "TerrainDecalPaged");
                const auto &geometry = placement_layout.wire;
                const auto &selectors = placement_layout.constants;
                std::uint64_t count = 0;
                for (std::size_t range = 0; range < group.range_counts.size(); ++range) {
                    group.range_counts[range] = wire::decode<std::uint32_t>(
                        payload.subspan(header.at(std::format("{}_count_{}", prefix, range)), 4));
                    count += group.range_counts[range];
                }
                const auto present =
                    wire::decode<std::uint64_t>(payload.subspan(header.at(std::format("{}_presence", prefix)), 8));
                if ((!present && count) || count > (payload.size() - cursor) / geometry.size) {
                    failure = {"invalid_content", "FF25 terrain decal instance ranges exceed the region payload"};
                    return false;
                }
                group.placements.reserve(static_cast<std::size_t>(count));
                for (std::size_t i = 0; i < count; ++i, cursor += geometry.size) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto row = payload.subspan(cursor, geometry.size);
                    const auto selector = wire::decode<std::uint16_t>(row.subspan(geometry.at("selector"), 2));
                    asset::SceneTerrainDecalPlacement placement;
                    placement.center = {wire::decode<float>(row.subspan(geometry.at("center_x"), 4)),
                        wire::decode<float>(row.subspan(geometry.at("center_y"), 4))};
                    placement.definition = static_cast<std::uint32_t>(selector & selectors.at("definition_mask"));
                    if (placement.definition >= definition_count ||
                        !std::isfinite(placement.center[0]) || !std::isfinite(placement.center[1])) {
                        failure = {"invalid_content", "FF25 terrain decal instance has an invalid position or definition"};
                        return false;
                    }
                    if (index == 0) {
                        const auto axis = [&](std::string_view name) {
                            return terrain_decal_axis(wire::decode<std::uint16_t>(row.subspan(geometry.at(name), 2)));
                        };
                        placement.half_axis_u = {axis("half_axis_u_x"), axis("half_axis_u_y")};
                        placement.half_axis_v = {axis("half_axis_v_x"), axis("half_axis_v_y")};
                    } else {
                        const auto page = wire::decode<std::uint32_t>(row.subspan(geometry.at("page"), 4));
                        placement.page = asset::SceneTerrainDecalPage{
                            static_cast<std::uint32_t>(page & selectors.at("page_index_mask")),
                            static_cast<std::uint16_t>(page >> selectors.at("page_level_shift"))};
                    }
                    // 原绘制行 +0x68 的翻转位由作者实例选择器的高位提供。
                    placement.blend_selector = static_cast<std::uint8_t>(
                        (selector >> selectors.at("blend_shift")) & selectors.at("blend_mask"));
                    placement.flip_u = (selector & selectors.at("flip_u_mask")) != 0;
                    placement.flip_v = (selector & selectors.at("flip_v_mask")) != 0;
                    constexpr float unorm8 = 1.f / 255.f;
                    placement.saturation = unorm8 * row[geometry.at("saturation")];
                    for (std::size_t channel = 0; channel < placement.tint.size(); ++channel) {
                        placement.tint[channel] = unorm8 * row[geometry.at("tint") + channel];
                    }
                    group.placements.push_back(placement);
                }
            }
            return true;
        }
    }

    const FeatureRecord *terrain_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View header, diagnostics::Failure &failure) {
        std::uint32_t build;
        const auto *profile = graph.model_layouts(header, failure, &build);
        if (!profile) {
            return nullptr;
        }
        const auto *layout = profile->features.root_for_source(117, header.size, build);
        if (!layout) {
            failure = {"unsupported_layout", "FF25 terrain root differs from the verified source layouts"};
        }
        return layout;
    }

    bool read_world_terrain_decal_regions(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        std::size_t definition_count,
        std::vector<asset::SceneTerrainDecalRegion> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        const auto *layout = terrain_layout(graph, header, failure);
        if (!layout) {
            return false;
        }
        const auto &descriptors = *layout->child("descriptors");
        const auto &region_table = *descriptors.element->child("buffers");
        const auto &embedded = *region_table.element->child("buffer");
        const auto &storage = *embedded.element->child("buffer");
        const auto region_bytes = region_table.stride;
        const auto data_at = embedded.offset + storage.offset;
        const auto extent_at = embedded.offset + storage.count_offset;
        const auto count = ff::zone::decode<std::uint16_t>(
            root.subspan(descriptors.offset + region_table.count_offset, region_table.count_width));
        std::optional<ff::zone::View> regions;
        if (!graph.resolve(header, descriptors.offset + region_table.offset, regions, failure)) {
            return false;
        }
        if ((regions ? regions->size : 0u) != std::size_t{count} * region_bytes) {
            failure = {"invalid_content", "FF25 terrain decal region table differs from its declaration"};
            return false;
        }

        std::vector<asset::SceneTerrainDecalRegion> prepared(count);
        for (std::size_t i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ff::zone::View region;
            ff::ByteSpan descriptor;
            std::optional<ff::zone::View> data;
            if (!graph.subview(*regions, i * region_bytes, region_bytes, region, failure) ||
                !graph.bytes(region, descriptor, failure) || !graph.resolve(region, data_at, data, failure)) {
                return false;
            }
            if (!data) {
                if (ff::zone::decode<std::uint64_t>(descriptor.subspan(data_at, 8))) {
                    prepared[i].diagnostic =
                        asset::DataDiagnostic{"missing_dependency", "FF25 terrain decal region payload is unavailable"};
                }
                continue;
            }
            ff::ByteSpan payload;
            if (!graph.bytes(*data, payload, failure)) {
                return false;
            }
            if (payload.size() != ff::zone::decode<std::uint32_t>(descriptor.subspan(extent_at, 4))) {
                prepared[i].diagnostic =
                    asset::DataDiagnostic{"invalid_content", "FF25 terrain decal region payload length differs from its declaration"};
                continue;
            }
            asset::SceneTerrainDecalRegion decoded;
            diagnostics::Failure reason;
            if (!decode_terrain_decal_region(
                    payload, graph.model_layouts().features, definition_count, decoded, reason, stop)) {
                if (!asset::isolatable_content_error(reason.code)) {
                    failure = std::move(reason);
                    return false;
                }
                prepared[i].diagnostic = asset::DataDiagnostic{reason.code, reason.message};
                continue;
            }
            prepared[i] = std::move(decoded);
        }
        output = std::move(prepared);
        return true;
    }

    bool read_world_terrain_high_lod(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        std::optional<asset::SceneTerrainPatchTopology> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        const auto *layout = terrain_layout(graph, header, failure);
        if (!layout) {
            return false;
        }
        // SP 085A55A8 / MP 08363A78 用声明的总索引数创建 16 位索引缓冲。
        // SP 085A4E70/80 / MP 08363340/50 向实际绘制发布网格数和每网格顶点数。
        const auto &chunks = *layout->child("chunks");
        const auto &indices = *chunks.element->child("high_lod_indices");
        const auto count =
            ff::zone::decode<std::uint32_t>(root.subspan(chunks.offset + indices.count_offset, indices.count_width));
        std::optional<ff::zone::View> view;
        if (!graph.resolve(header, chunks.offset + indices.offset, view, failure)) {
            return false;
        }
        if ((view ? view->size : 0) != std::uint64_t{count} * indices.stride) {
            failure = {"invalid_content", "FF25 terrain high LOD index bytes differ from their native declaration"};
            return false;
        }
        if (!count) {
            output.reset();
            return true;
        }
        ff::ByteSpan bytes;
        if (!graph.bytes(*view, bytes, failure)) {
            return false;
        }
        asset::SceneTerrainPatchTopology prepared;
        prepared.patch_count =
            ff::zone::decode<std::uint32_t>(root.subspan(chunks.offset + chunks.element->wire.at("patch_count"), 4));
        prepared.vertices_per_patch = ff::zone::decode<std::uint32_t>(
            root.subspan(chunks.offset + chunks.element->wire.at("vertices_per_patch"), 4));
        prepared.indices.reserve(count);
        for (std::size_t offset = 0; offset < bytes.size(); offset += indices.stride) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            prepared.indices.push_back(ff::zone::decode<std::uint16_t>(bytes.subspan(offset, sizeof(std::uint16_t))));
        }
        if (!prepared.valid()) {
            failure = {"invalid_content", "FF25 terrain high LOD index references a vertex outside its native grid"};
            return false;
        }
        output = std::move(prepared);
        return true;
    }

    bool read_world_color_distribution(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        WorldColorDistribution &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        std::uint32_t build;
        const auto *profile = graph.model_layouts(header, failure, &build);
        if (!profile) {
            return false;
        }
        const auto *layout = profile->features.root_for_source(117, header.size, build);
        if (!layout || !layout->wire.fields.contains("color_default")) {
            failure = {"unsupported_layout", "Unverified terrain color distribution layout"};
            return false;
        }
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        const auto word = [&](std::size_t offset) {
            return ff::zone::decode<std::uint32_t>(root.subspan(offset, 4));
        };
        const auto number = [&](std::size_t offset) {
            return std::bit_cast<float>(word(offset));
        };
        WorldColorDistribution result;
        result.value = number(layout->wire.at("color_default"));
        if (!std::isfinite(result.value)) {
            failure = {"invalid_content", "Non-finite instance color default"};
            return false;
        }
        if (result.value < 0 &&
            !graph.asset_field(header, layout->child("image_b")->offset, ff::zone::image_kind, result.image, failure)) {
            return false;
        }
        if (result.image) {
            const auto bounds = layout->wire.at("color_bounds");
            const float spacing = number(layout->wire.at("color_spacing"));
            result.dimension = word(layout->wire.at("color_dimension"));
            if (result.dimension < 2 || !std::isfinite(spacing) || spacing <= 0) {
                failure = {"invalid_content", "Invalid terrain color grid"};
                return false;
            }
            // 视图原点在生产与采样两端抵消。原生 XY 到 texel 中心。
            const float inverse = 1.f / float(result.dimension);
            const float scale = inverse / spacing;
            result.mapping = {scale,
                scale,
                (number(bounds + 8) + number(bounds) * .5f) * scale + .5f * inverse,
                (number(bounds + 12) + number(bounds + 4) * .5f) * scale + .5f * inverse};
            if (!std::ranges::all_of(result.mapping, [](float x) {
                return std::isfinite(x);
            })) {
                failure = {"invalid_content", "Invalid terrain color bounds"};
                return false;
            }
        }
        output = result;
        return true;
    }

    bool read_world_terrain_texture_bindings(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        WorldTerrainTextureBindings &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        const auto *layout = terrain_layout(graph, header, failure);
        if (!layout) {
            return false;
        }
        // MP 021B1280 / SP 022B7AF0 仅发布原 +8 等于 1 的地形源。
        WorldTerrainTextureBindings result;
        result.enabled = root[layout->wire.at("avt_enabled")] == layout->constants.at("avt_enabled_value");
        if (!result.enabled) {
            output = std::move(result);
            return true;
        }
        const auto &chunks = *layout->child("chunks");
        const auto &descriptors = *layout->child("descriptors");
        const auto &layer_rows = *chunks.element->child("meshes");
        const auto &decal_rows = *chunks.element->child("materials");
        const auto &projected_rows = *descriptors.element->child("groups");
        const auto &image_rows = *layout->child("images");
        const auto count = [&](std::size_t offset) {
            return ff::zone::decode<std::uint32_t>(root.subspan(offset, 4));
        };
        // 两侧 GPU 生产器仅使用序列表的运行时层数前缀。
        const auto layer_count = count(chunks.offset + chunks.element->wire.at("avt_layer_count"));
        const auto layer_table_count = count(chunks.offset + layer_rows.count_offset);
        const auto decal_count = count(chunks.offset + decal_rows.count_offset);
        const auto image_count = count(image_rows.count_offset);
        const auto projected_decal_count = count(descriptors.offset + projected_rows.count_offset);
        if (layer_count > layer_table_count) {
            failure = {"invalid_content", "FF25 AVT layer count exceeds the authored terrain layer table"};
            return false;
        }
        const auto table =
            [&](std::size_t offset, std::size_t rows, std::size_t stride, std::optional<ff::zone::View> &view) {
            if (!graph.resolve(header, offset, view, failure)) {
                return false;
            }
            if ((view ? view->size : 0) != rows * stride) {
                failure = {"invalid_content", "FF25 AVT terrain table extent does not match the authored count"};
                return false;
            }
            return true;
        };
        std::optional<ff::zone::View> layer_table, decal_table, projected_decal_table;
        if (!table(chunks.offset + layer_rows.offset, layer_table_count, layer_rows.stride, layer_table) ||
            !table(chunks.offset + decal_rows.offset, decal_count, decal_rows.stride, decal_table) ||
            !table(descriptors.offset + projected_rows.offset,
                projected_decal_count,
                projected_rows.stride,
                projected_decal_table) ||
            !table(image_rows.offset, image_count, image_rows.stride, result.image_table)) {
            return false;
        }

        ff::ByteSpan images;
        if (result.image_table && !graph.bytes(*result.image_table, images, failure)) {
            return false;
        }
        result.referenced_images.resize(image_count);
        const auto missing_index = layout->constants.at("missing_image_index");
        const auto image_pointer = image_rows.element->fields.front().offset;
        const auto bind_row = [&](ff::ByteSpan indices, const auto &slots, auto &row) {
            for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                const auto index = ff::zone::decode<std::uint16_t>(indices.subspan(slots[slot], 2));
                if (index == missing_index || index >= image_count) {
                    continue;
                }
                if (ff::zone::decode<std::uint64_t>(
                        images.subspan(std::size_t{index} * image_rows.stride + image_pointer, 8))) {
                    result.referenced_images[index] = true;
                    row[slot] = index;
                }
            }
        };
        // MP 08364A90 / SP 085A6510: 原 20 B 索引重排至 TerrainLayerData 的 0x64..0x84。
        const auto &layer_indices = *layer_rows.element->child("image_indices");
        const auto layer_slots = terrain_image_offsets<9>(layer_indices.element->wire);
        result.layers.resize(layer_count);
        for (std::size_t i = 0; i < result.layers.size(); ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ff::zone::View layer;
            std::optional<ff::zone::View> indices;
            if (!graph.subview(*layer_table, i * layer_rows.stride, layer_rows.stride, layer, failure) ||
                !graph.resolve(layer, layer_indices.offset, indices, failure)) {
                return false;
            }
            if (!indices || indices->size != layer_indices.stride) {
                failure = {"invalid_content", "FF25 AVT terrain layer has no complete image index table"};
                return false;
            }
            ff::ByteSpan bytes;
            if (!graph.bytes(*indices, bytes, failure)) {
                return false;
            }
            bind_row(bytes, layer_slots, result.layers[i]);
        }
        // MP 08364DC0 / SP 085A6850: 六个程序化贴花索引重排至 TerrainPDMData 的 0..0x14。
        const auto decal_slots = terrain_image_offsets<6>(decal_rows.element->wire);
        result.procedural_decals.resize(decal_count);
        ff::ByteSpan decals;
        if (decal_table && !graph.bytes(*decal_table, decals, failure)) {
            return false;
        }
        for (std::size_t i = 0; i < result.procedural_decals.size(); ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            bind_row(
                decals.subspan(i * decal_rows.stride, decal_rows.stride), decal_slots, result.procedural_decals[i]);
        }

        // MP 07D87470 / SP 07EE7080 将图像引用写入绘制行的 0x30、0x34、0x38、0x40、0x44、0x48。
        // 0x3c 始终使用渲染器内部的固定图像。MP 参数行的图像索引比 SP 后移 8 B。
        const auto projected_decal_slots = terrain_image_offsets<6>(projected_rows.element->wire);
        ff::ByteSpan projected_decals;
        if (projected_decal_table && !graph.bytes(*projected_decal_table, projected_decals, failure)) {
            return false;
        }
        result.projected_decals.resize(projected_decal_count);
        for (std::size_t i = 0; i < result.projected_decals.size(); ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto indices = projected_decals.subspan(i * projected_rows.stride, projected_rows.stride);
            bind_row(indices, projected_decal_slots, result.projected_decals[i]);
        }
        output = std::move(result);
        return true;
    }

    std::optional<WorldWeatherDepthSource> world_weather_depth_source(
        const FeatureRecord &layout, fastfile::ByteSpan world) {
        if (!layout.wire.fields.contains("weather_depth_selector")) {
            return std::nullopt;
        }
        const auto selector = layout.wire.at("weather_depth_selector");
        const auto minimum = layout.wire.at("weather_depth_minimum");
        const auto maximum = layout.wire.at("weather_depth_maximum");
        return WorldWeatherDepthSource{selector,
            minimum,
            maximum,
            world[selector],
            fastfile::zone::decode<float>(world.subspan(minimum, 4)),
            fastfile::zone::decode<float>(world.subspan(maximum, 4))};
    }

    bool read_world_weather_depth_tile_slots(const fastfile::PackageGraph &graph,
        fastfile::zone::View collision,
        std::vector<WorldWeatherDepthTileSlot> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto *layout = collision_map_layout(graph, collision, failure);
        if (!layout) {
            return false;
        }
        const auto &grid_field = *layout->child("weather_depth_grid");
        const auto &grid = *grid_field.element;
        const auto &cells = *grid.child("cells");
        const auto grid_size = *cells.fixed_count;
        const auto grid_width = grid.constants.at("grid_width");
        const auto origin = -static_cast<float>(grid.constants.at("origin_distance"));
        const auto tile_extent = static_cast<float>(grid.constants.at("tile_extent"));
        const auto &entries = *cells.element->child("entries");
        const auto &tile = *entries.element->child("tile");
        std::optional<ff::zone::View> table;
        if (!graph.resolve(collision, grid_field.offset, table, failure)) {
            return false;
        }
        std::vector<WorldWeatherDepthTileSlot> slots;
        if (!table) {
            output.clear();
            return true;
        }
        if (table->size != grid_field.stride) {
            failure = {"invalid_content", "FF25 ColMap weather depth tile grid has invalid extent"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(*table, fields, failure)) {
            return false;
        }
        // SP 089cc2af–089cc31d / MP 08b61410: 每个原格位置选择候选，默认保留候选序列首项。
        for (std::uint32_t index = 0; index < grid_size; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto offset = cells.offset + index * cells.stride;
            const auto count =
                ff::zone::decode<std::uint32_t>(fields.subspan(offset + entries.count_offset, entries.count_width));
            if (!count) {
                continue;
            }
            std::optional<ff::zone::View> candidates;
            if (!graph.resolve(*table, offset + entries.offset, candidates, failure)) {
                return false;
            }
            if (!candidates || candidates->size != std::uint64_t(count) * entries.stride) {
                failure = {"dependency_unresolved", "FF25 ColMap weather depth candidates do not match their count"};
                return false;
            }
            slots.push_back({index,
                count,
                *candidates,
                tile.offset,
                tile.kind,
                {origin + tile_extent * static_cast<float>(index % grid_width),
                    origin + tile_extent * static_cast<float>(index / grid_width)},
                tile_extent});
        }
        output = std::move(slots);
        return true;
    }

    bool read_world_weather_depth_nodes(const fastfile::PackageGraph &graph,
        fastfile::zone::View tile,
        const StreamReader &read_stream,
        std::vector<asset::SceneWeatherDepthNode> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        ff::ByteSpan fields;
        if (!graph.bytes(tile, fields, failure)) {
            return false;
        }
        const auto *profile = graph.model_layouts(tile, failure);
        if (!profile) {
            return false;
        }
        const auto *layout = profile->features.root_for_extent(302, fields.size());
        if (!layout) {
            failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion tile header"};
            return false;
        }
        const auto word = [&](std::string_view name) {
            return ff::zone::decode<std::uint32_t>(fields.subspan(layout->wire.at(name), 4));
        };
        const auto height = [&](std::string_view name) {
            return ff::zone::decode<float>(fields.subspan(layout->wire.at(name), 4));
        };
        const auto min_z = height("min_z"), max_z = height("max_z");
        const auto node_count = word("node_count");
        const auto last_level = fields[layout->wire.at("last_level")];
        const auto &levels = *layout->child("levels");
        const auto level_offset = [&](std::uint32_t level) {
            const auto at = levels.offset + level * levels.stride + levels.element->wire.at("offset");
            return ff::zone::decode<std::uint32_t>(fields.subspan(at, 4));
        };
        if (!std::isfinite(min_z) || !std::isfinite(max_z) || min_z > max_z || !std::isfinite(max_z - min_z) ||
            last_level >= *levels.fixed_count || node_count < 4 || node_count % 4 || level_offset(0) != 0) {
            failure = {"invalid_content", "FF25 indoor exclusion tile tree bounds or root is invalid"};
            return false;
        }
        const auto damage_count = word("damage_count");
        const auto &node_record = profile->features.records.at("IndoorExclusionPackedNode");
        const auto &node = node_record.wire;
        const auto &damage = profile->features.records.at("IndoorExclusionDamageRow").wire;
        const auto &descriptor_layout = profile->features.records.at("IndoorExclusionMetadata").wire;
        const auto node_bytes = std::size_t(node_count) * node.size;
        const auto &buffer = profile->features.buffer.wire;
        const auto buffer_offset = layout->child("nodes")->offset;
        const auto buffer_word = [&](std::string_view name) {
            return ff::zone::decode<std::uint32_t>(fields.subspan(buffer_offset + buffer.at(name), 4));
        };
        ff::ByteSpan packed, damage_records;
        StreamData stream;
        if (buffer_word("active") == layout->constants.at("resident_active") &&
            buffer_word("serialized_size") == node_bytes) {
            if (damage_count) {
                failure = {"unsupported_layout", "Unsupported FF25 resident indoor exclusion damage buffer"};
                return false;
            }
            std::optional<ff::zone::View> nodes;
            if (!graph.resolve(tile, buffer_offset + buffer.at("external_bytes"), nodes, failure)) {
                return false;
            }
            if (!nodes || nodes->size != node_bytes) {
                failure = {"dependency_unresolved", "FF25 resident indoor exclusion nodes are missing"};
                return false;
            }
            if (!graph.bytes(*nodes, packed, failure)) {
                return false;
            }
        } else {
            std::optional<ff::zone::View> descriptors;
            if (!graph.resolve(tile, buffer_offset + buffer.at("inline_bytes"), descriptors, failure)) {
                return false;
            }
            ff::ByteSpan metadata;
            if (descriptors && !graph.bytes(*descriptors, metadata, failure)) {
                return false;
            }
            const auto key =
                ff::zone::decode<std::uint64_t>(fields.subspan(buffer_offset + buffer.at("stream_key"), 8));
            const auto metadata_word = [&](std::string_view name) {
                return ff::zone::decode<std::uint32_t>(metadata.subspan(descriptor_layout.at(name), 4));
            };
            if (!key || (buffer_word("active") & layout->constants.at("stream_disabled_mask")) ||
                (buffer_word("flags") & layout->constants.at("unsupported_flags")) ||
                metadata.size() != descriptor_layout.size || metadata_word("node_offset") != 0 ||
                metadata_word("node_stride") != node.size || metadata_word("node_count") != node_count ||
                metadata_word("damage_count") != damage_count) {
                failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion node stream variant"};
                return false;
            }
            std::size_t stream_bytes = node_bytes;
            if (damage_count) {
                if (metadata_word("damage_offset") != node_bytes || metadata_word("damage_stride") != damage.size) {
                    failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion damage stream variant"};
                    return false;
                }
                // 原变体将节点和破坏记录放入同一流，完整上传按 16 字节对齐。
                const auto data_bytes = node_bytes + std::size_t(damage_count) * damage.size;
                const auto align_mask = layout->constants.at("stream_alignment") - 1;
                stream_bytes = (data_bytes + align_mask) & ~align_mask;
            }
            if (!read_stream(key, stream_bytes, stream, failure)) {
                return false;
            }
            if (stream.bytes.size() != stream_bytes) {
                failure = {"invalid_content", "FF25 indoor exclusion node stream length differs from its declaration"};
                return false;
            }
            const ff::ByteSpan bytes = stream.bytes;
            packed = bytes.first(node_bytes);
            damage_records = bytes.subspan(node_bytes, std::size_t(damage_count) * damage.size);
        }

        std::vector<asset::SceneWeatherDepthNode> nodes(node_count);
        const auto height_scale =
            (max_z - min_z) * std::ldexp(1.f, -static_cast<int>(node_record.constants.at("height_bits")));
        const auto tag_mask = node_record.constants.at("tag_mask");
        const auto value_shift = node_record.constants.at("value_shift");
        const auto empty_tag = node_record.constants.at("empty_tag");
        const auto height_tag = node_record.constants.at("height_tag");
        const auto branch_tag = node_record.constants.at("branch_tag");
        const auto damage_tag = node_record.constants.at("damage_tag");
        // MP 与 SP 的 cs_indoor_exclusion_decompress 先解象限节点标签，再读高度或下一层子组。
        for (std::uint32_t level = 0; level <= last_level; ++level) {
            const auto begin = level_offset(level);
            const auto end = level < last_level ? level_offset(level + 1) : node_count;
            const auto next_end = level + 1 < last_level ? level_offset(level + 2) : node_count;
            if (begin > end || end > next_end || next_end > node_count || end % 4 || next_end % 4 ||
                (level == 0 && end < 4)) {
                failure = {"invalid_content", "FF25 indoor exclusion tree level offsets are invalid"};
                return false;
            }
            for (auto node_index = begin; node_index < end; ++node_index) {
                if ((node_index & 4095u) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto at = std::size_t(node_index) * node.size + node.at("tagged_node");
                const auto value = ff::zone::decode<std::uint32_t>(packed.subspan(at, 4));
                const auto tag = value & tag_mask;
                const auto bits = value >> value_shift;
                if (tag == height_tag) {
                    nodes[node_index].height = static_cast<float>(bits) * height_scale + min_z;
                } else if (tag == branch_tag && level < last_level) {
                    const auto child = std::uint64_t(end) + std::uint64_t(bits) * 4u;
                    if (child + 4 > next_end) {
                        failure = {"invalid_content", "FF25 indoor exclusion child group is outside the next level"};
                        return false;
                    }
                    nodes[node_index].first_child = static_cast<std::uint32_t>(child);
                } else if (tag == damage_tag && !damage_records.empty() && bits < damage_count) {
                    // 原 t1 记录的首高度用于状态位为 0 的完整瓦片，普通预览保持此初始状态。
                    const auto offset = std::size_t(bits) * damage.size + damage.at("intact_height");
                    const auto intact = ff::zone::decode<std::uint32_t>(damage_records.subspan(offset, 4));
                    nodes[node_index].height = static_cast<float>(intact) * height_scale + min_z;
                } else if (tag != empty_tag && tag != branch_tag) {
                    failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion node tag"};
                    return false;
                }
            }
        }
        output = std::move(nodes);
        return true;
    }

    std::uint16_t world_weather_volume_count(const FeatureRecord &layout, fastfile::ByteSpan row) {
        // MP 08a331e7、SP 0889f270 / 088a05ee。
        const auto &descriptors = *layout.child("rows_28");
        return fastfile::zone::decode<std::uint16_t>(row.subspan(descriptors.count_offset, descriptors.count_width));
    }

    WorldWeatherVolumeDescriptor world_weather_volume_descriptor(
        const FeatureRecord &layout, fastfile::ByteSpan bytes) {
        // MP 08a2b357–08a2b3e7、SP 0889c266–0889c2f3；图像选择见 MP 08a36220、SP 088a20d0。
        const auto amount = [&](std::string_view name, std::size_t lane = 0) {
            return fastfile::zone::decode<float>(
                bytes.subspan(layout.wire.at(name) + lane * sizeof(float), sizeof(float)));
        };
        const auto word = [&](std::string_view name) {
            return fastfile::zone::decode<std::uint32_t>(bytes.subspan(layout.wire.at(name), sizeof(std::uint32_t)));
        };
        const auto pair = [&](std::string_view name) {
            return std::array{amount(name), amount(name, 1)};
        };
        return {{amount("auxiliary_amount"), amount("base_wetness"), amount("puddle_amount")},
            amount("classified_layer_amount"),
            amount("lower_layer_amount"),
            amount("edge_reciprocal_width"),
            word("header_word"),
            word("channel_mask"),
            {word("image_index_first"), word("image_index_second")},
            word("source_word_34"),
            pair("first_projection_extent"),
            pair("first_projection_scale"),
            pair("first_projection_offset"),
            {amount("first_projection_border"),
                amount("first_projection_border", 1),
                amount("first_projection_border", 2)},
            pair("second_projection_extent"),
            pair("second_projection_scale"),
            pair("second_projection_offset"),
            {amount("second_projection_border"),
                amount("second_projection_border", 1),
                amount("second_projection_border", 2),
                amount("second_projection_border", 3)},
            pair("rain_projection_extent"),
            pair("rain_projection_scale"),
            pair("rain_projection_offset"),
            amount("rain_projection_border")};
    }

    asset::SceneWeatherVolumeBounds world_weather_volume_bounds(const FeatureRecord &layout, fastfile::ByteSpan bytes) {
        // MP 08a2b0a3–08a2b169、SP 0889bfb0–0889c081。
        const auto vector = [&](std::size_t offset) {
            return asset::Vec3{fastfile::zone::decode<float>(bytes.subspan(offset, 4)),
                fastfile::zone::decode<float>(bytes.subspan(offset + 4, 4)),
                fastfile::zone::decode<float>(bytes.subspan(offset + 8, 4))};
        };
        const auto axes = layout.wire.at("axes");
        return {vector(layout.wire.at("center")),
            {vector(axes), vector(axes + 3 * sizeof(float)), vector(axes + 6 * sizeof(float))},
            vector(layout.wire.at("half_extent"))};
    }

    bool read_world_weather_projection_table(const fastfile::PackageGraph &graph,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        fastfile::ByteSpan row_bytes,
        WorldWeatherProjectionGroup group,
        WorldWeatherProjectionTable &output,
        diagnostics::Failure &failure) {
        // MP 08a36271/08a3628c，SP 088a2121/088a213c。原加载器的 U32 计数在指针前 8 B。
        const auto &field = *layout.child(group == WorldWeatherProjectionGroup::first ? "rows_60" : "rows_70");
        const auto &image = *field.element->child("image");
        WorldWeatherProjectionTable table{
            .count = fastfile::zone::decode<std::uint32_t>(row_bytes.subspan(field.count_offset, field.count_width)),
            .slot = field.offset,
            .stride = field.stride,
            .image_slot = image.offset,
            .image_kind = image.kind,
            .absent_index = static_cast<std::uint32_t>(layout.constants.at("absent_image_index"))};
        if (table.count != 0 && !graph.resolve(rows, row_offset + table.slot, table.images, failure)) {
            return false;
        }
        output = table;
        return true;
    }

    bool read_world_weather_projection_image(const fastfile::PackageGraph &graph,
        const WorldWeatherProjectionTable &table,
        std::uint32_t index,
        std::optional<fastfile::zone::View> &output,
        diagnostics::Failure &failure) {
        if (index == table.absent_index) {
            output.reset();
            return true;
        }
        if (index >= table.count) {
            failure = {"invalid_content", "FF25 weather volume projection index is outside its author table"};
            return false;
        }
        if (!table.images || table.images->size != std::uint64_t(table.count) * table.stride) {
            failure = {"dependency_unresolved", "FF25 weather volume projection table is unbound or has invalid extent"};
            return false;
        }
        return graph.asset_field(
            *table.images, std::size_t(index) * table.stride + table.image_slot, table.image_kind, output, failure);
    }

    bool read_world_weather_volumes(const fastfile::PackageGraph &graph,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        std::uint16_t count,
        WorldWeatherPuddlePage puddle_page,
        std::vector<asset::SceneWeatherVolume> &output,
        diagnostics::Failure &failure) {
        const auto &descriptor_field = *layout.child("rows_28");
        const auto &bounds_field = *layout.child("rows_30");
        std::optional<fastfile::zone::View> descriptors, bounds;
        if (!graph.resolve(rows, row_offset + descriptor_field.offset, descriptors, failure) ||
            !graph.resolve(rows, row_offset + bounds_field.offset, bounds, failure)) {
            return false;
        }
        if (!descriptors || !bounds) {
            failure = {"dependency_unresolved", "FF25 Weather volume has an unbound descriptor or boundary table"};
            return false;
        }
        if (!descriptor_field.element || descriptors->size != std::size_t(count) * descriptor_field.stride ||
            bounds->size != std::size_t(count) * bounds_field.stride) {
            failure = {"unsupported_layout", "FF25 Weather volume descriptor or boundary has an unsupported layout"};
            return false;
        }
        fastfile::ByteSpan descriptor_bytes, bounds_bytes;
        if (!graph.bytes(*descriptors, descriptor_bytes, failure) || !graph.bytes(*bounds, bounds_bytes, failure)) {
            return false;
        }
        std::vector<asset::SceneWeatherVolume> records;
        records.reserve(count);
        const auto absent_image = layout.constants.at("absent_image_index");
        for (std::size_t index = 0; index < count; ++index) {
            const auto descriptor = world_weather_volume_descriptor(*descriptor_field.element,
                descriptor_bytes.subspan(index * descriptor_field.stride, descriptor_field.stride));
            asset::SceneWeatherVolume record{
                world_weather_volume_bounds(
                    *bounds_field.element, bounds_bytes.subspan(index * bounds_field.stride, bounds_field.stride)),
                descriptor.classified_layer_amount,
                descriptor.lower_layer_amount};
            // SP cs_weather_hash_grid_compute_no_3d %225, %234, %356, %372；MP 使用同一描述符布局。
            record.classified_input = asset::SceneWeatherVolumeClassifiedInput{
                .edge_reciprocal_width = descriptor.edge_reciprocal_width,
                .priority = static_cast<std::uint8_t>(descriptor.header_word >> 24),
                .contributes_base = (descriptor.channel_mask & 0x10u) == 0,
                .subtracts_projection = (descriptor.channel_mask & 0x2u) != 0,
                .projection_extent = descriptor.first_projection_extent,
                .projection_scale = descriptor.first_projection_scale,
                .projection_offset = descriptor.first_projection_offset,
                .projection_border = descriptor.first_projection_border,
                .projection_image_index = descriptor.image_indices[0],
                .secondary_projection_image_index = descriptor.image_indices[1]};
            if (descriptor.image_indices[1] != absent_image) {
                record.classified_input->secondary_projection.emplace(asset::SceneWeatherVolumeSecondaryProjection{
                    descriptor.second_projection_extent, descriptor.second_projection_scale,
                    descriptor.second_projection_offset, descriptor.second_projection_border});
            }
            if (puddle_page == WorldWeatherPuddlePage::nearest_xy) {
                // MP CS8F06 %303–%327、%447–%477：+0x10 乘首图的 R、G 或 B 后进入页 0 的 B。
                const bool claims_base = (descriptor.header_word & 4u) != 0;
                asset::SceneWeatherVolumePuddleInput puddle{
                    .amount = claims_base ? descriptor.auxiliary_amounts[2] : 0.f, .claims_base = claims_base};
                if (*puddle.amount != 0.f && (descriptor.channel_mask & 8u) != 0 &&
                    descriptor.image_indices[0] != absent_image) {
                    puddle.projection_channel = static_cast<std::uint8_t>(
                        ((descriptor.channel_mask & 2u) != 0) + ((descriptor.channel_mask & 4u) != 0));
                }
                record.puddle_input = puddle;
            } else if (puddle_page == WorldWeatherPuddlePage::spatial) {
                // SP CS09E8 %163、%356–%363、%384–%385：+0x10 乘首图的 R 或 G。
                asset::SceneWeatherVolumePuddleInput puddle{.amount = descriptor.auxiliary_amounts[2],
                    .claims_base = true, .spatial = true};
                if ((descriptor.channel_mask & 4u) != 0 && descriptor.image_indices[0] != absent_image) {
                    puddle.projection_channel = (descriptor.channel_mask & 2u) != 0 ? 1 : 0;
                }
                record.puddle_input = puddle;
            }
            if (!record.valid()) {
                failure = {"invalid_content", "FF25 Weather volume has nonfinite strengths or invalid bounds"};
                return false;
            }
            records.push_back(record);
        }
        output = std::move(records);
        return true;
    }

    bool read_world_nearest_wetness(const fastfile::PackageGraph &graph,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        std::vector<asset::SceneWeatherVolume> &volumes,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto &descriptor_field = *layout.child("rows_28");
        const auto &configurations_field = *layout.child("rows_48");
        const auto &configuration_slot = *configurations_field.element->child("weather_volume");
        const auto absent_image = layout.constants.at("absent_image_index");
        std::optional<ff::zone::View> descriptors, configurations;
        if (!graph.resolve(rows, row_offset + descriptor_field.offset, descriptors, failure) ||
            !graph.resolve(rows, row_offset + configurations_field.offset, configurations, failure)) {
            return false;
        }
        const auto stride = descriptor_field.stride;
        if (!descriptor_field.element || !descriptors || descriptors->size != volumes.size() * stride ||
            !configurations || configurations->size != volumes.size() * configurations_field.stride) {
            failure = {"invalid_content", "FF25 nearest wetness descriptor and Weather tables differ from the declared extent"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(*descriptors, fields, failure)) {
            return false;
        }
        std::vector<asset::SceneWeatherVolumeNearestWetness> wetness;
        wetness.reserve(volumes.size());
        for (std::size_t index = 0; index < volumes.size(); ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto descriptor =
                world_weather_volume_descriptor(*descriptor_field.element, fields.subspan(index * stride, stride));
            // CS8F06 %234–%242：位 0 会将第三图的雨水累计值加入 R。
            if ((descriptor.header_word & 1u) != 0) {
                return true;
            }
            const std::array amounts{descriptor.auxiliary_amounts[1], descriptor.auxiliary_amounts[2]};
            if (!std::ranges::all_of(amounts, [](float value) { return std::isfinite(value); })) {
                failure = {"invalid_content", "FF25 nearest wetness has nonfinite authored amounts"};
                return false;
            }
            // MP 087a7e78–087a7f49 根据帧值重设覆盖位。仅 +0x18 非零时还依赖频道 5 的曲线。
            const bool direct_coverage = amounts != std::array{0.f, 0.f} ||
                descriptor.classified_layer_amount != 0.f || (descriptor.channel_mask & 0xf0u) != 0;
            if (!direct_coverage && descriptor.lower_layer_amount != 0.f) {
                failure = {"unsupported_layout", "FF25 nearest wetness coverage requires the regional Weather channel 5 curve"};
                return false;
            }
            if (direct_coverage != volumes[index].puddle_input->claims_base) {
                failure = {"unsupported_layout", "FF25 nearest wetness authored and frame coverage bits differ"};
                return false;
            }
            std::optional<ff::zone::View> configuration;
            if (!graph.asset_field(*configurations,
                    index * configurations_field.stride + configuration_slot.offset,
                    configuration_slot.kind,
                    configuration,
                    failure)) {
                return false;
            }
            if (!configuration) {
                failure = {"missing_dependency", "FF25 nearest wetness has an unbound regional Weather"};
                return false;
            }
            ff::ByteSpan weather;
            if (!graph.bytes(*configuration, weather, failure)) {
                return false;
            }
            // MP 0879cf43–0879cf81 / 0ae61ea0：低八位全开时各原播放列表模式均保留该区域。
            const auto *profile = graph.model_layouts(*configuration, failure);
            if (!profile) {
                return false;
            }
            const auto *source = profile->features.root_for_extent(configuration_slot.kind, weather.size());
            if (!source || source->constants.at("legacy_surface") ||
                (ff::zone::decode<std::uint32_t>(weather.subspan(source->wire.at("selection_mask"), 4)) & 0xffu) !=
                    0xffu) {
                failure = {"unsupported_layout", "FF25 nearest wetness uses an unverified regional Weather selection mask"};
                return false;
            }
            asset::SceneWeatherVolumeNearestWetness input{.amounts = amounts};
            // CS8F06 %295–%324：+0x0c 乘首图的 R；位 1 占用 R 时改读 G。
            if (amounts[0] != 0.f && (descriptor.channel_mask & 4u) != 0 &&
                descriptor.image_indices[0] != absent_image) {
                input.projection_channel = (descriptor.channel_mask & 2u) != 0 ? 1 : 0;
            }
            wetness.push_back(input);
        }
        for (std::size_t index = 0; index < volumes.size(); ++index) {
            volumes[index].nearest_wetness = wetness[index];
        }
        return true;
    }

    bool read_world_environment_presets(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        std::optional<WorldEnvironmentPresets> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        const auto *body = world_body_layout(graph, world, failure);
        if (!body) {
            return false;
        }
        const auto &source_field = *body->child("world_tail");
        const auto slot = source_field.offset;
        const auto &layout = *source_field.element;
        std::optional<ff::zone::View> source;
        if (!graph.resolve(world, slot, source, failure)) {
            return false;
        }
        if (!source) {
            output.reset();
            return true;
        }
        if (source->size != layout.wire.size) {
            failure = {"unsupported_layout", "FF25 World environment preset owner extent differs"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(*source, fields, failure)) {
            return false;
        }
        // MP 085e2b96–085e2c55 与 SP 08462876–0846292b 使用模式 8。
        const auto &rows = *layout.child("preset_rows");
        const auto mode_count_slot = layout.wire.at("mode_8_count");
        const auto flags_slot = layout.wire.at("preset_flags");
        WorldEnvironmentPresets presets{.layout = &layout,
            .gain_layout = rows.element,
            .row_bytes = rows.stride,
            .world_slot = slot,
            .row_count_slot = rows.count_offset,
            .mode_count_slot = mode_count_slot,
            .flags_slot = flags_slot,
            .row_count = ff::zone::decode<std::uint32_t>(fields.subspan(rows.count_offset, rows.count_width)),
            .mode_count = ff::zone::decode<std::uint32_t>(fields.subspan(mode_count_slot, 4)),
            .flags = ff::zone::decode<std::uint16_t>(fields.subspan(flags_slot, 2)),
            .owner = *source};
        if (!graph.resolve(*source, rows.offset, presets.rows, failure)) {
            return false;
        }
        if (presets.row_count && !presets.rows) {
            failure = {"missing_dependency", "FF25 environment preset rows are unbound"};
            return false;
        }
        if (presets.rows && presets.rows->size != std::uint64_t(presets.row_count) * presets.row_bytes) {
            failure = {"invalid_content", "FF25 environment preset table extent differs from its declared rows"};
            return false;
        }
        output = presets;
        return true;
    }

    const FeatureRecord *world_weather_layer_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View layer, diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(layer, failure);
        return profile ? profile->features.root_for_extent(372, layer.size) : nullptr;
    }

    std::size_t world_weather_layer_group(const FeatureRecord &layout, std::uint32_t group) {
        const auto &groups = *layout.child("groups");
        return groups.offset + group * groups.stride;
    }

    std::size_t world_weather_layer_image_slot(
        const FeatureRecord &layout, fastfile::ByteSpan fields, std::size_t group) {
        // MP 085ad38b、SP 087fe918。作者字节相交时整体切换至局部图组。
        const auto &row = layout.child("groups")->element->wire;
        const auto flags = fields[group + row.at("override_flags")];
        return (flags & fields[group + row.at("override_mask")]) != 0 ? group : layout.child("common")->offset;
    }

    bool world_weather_layer_enabled(
        const FeatureRecord &layout, fastfile::ByteSpan fields, const WorldWeatherSpatialRoute &route) {
        if (route.author_field.empty()) {
            return true;
        }
        const auto &common = *layout.child("common");
        return fields[common.offset + common.element->wire.at(route.author_field)] ==
            layout.constants.at("author_enabled");
    }

    const FeatureRecord *world_weather_state_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View state, diagnostics::Failure &failure) {
        const fastfile::LoadedZone *owner;
        if (!graph.origin(state, owner, failure)) {
            return nullptr;
        }
        const auto &profile = *owner->session->wire_body().model_layouts;
        const auto *layout =
            profile.features.root_for_extent(257, state.size, owner->session->configured_record_variant(state));
        if (!layout) {
            failure = {"unsupported_layout", "FF25 WeatherState has no layout for its source"};
        }
        return layout;
    }

    bool world_weather_clock(const fastfile::PackageGraph &graph,
        fastfile::zone::View state,
        fastfile::ByteSpan fields,
        std::optional<WorldWeatherClockSource> &output,
        diagnostics::Failure &failure) {
        const auto *layout = world_weather_state_layout(graph, state, failure);
        if (!layout) {
            return false;
        }
        if (!layout->constants.at("clock_available")) {
            output.reset();
            return true;
        }
        const auto compact_mp = layout->constants.at("compact_mp") != 0;
        const auto minutes_slot = static_cast<std::uint32_t>(layout->wire.at("minutes"));
        const auto end_policy_slot = static_cast<std::uint32_t>(layout->wire.at("end_policy"));
        const auto minutes = fastfile::zone::decode<float>(fields.subspan(minutes_slot, 4));
        // 新版 MP 0ae5d75b–0ae5d809 与旧版均先转秒，再乘毫秒并截断为整数。
        const float milliseconds = (minutes * 60.f) * 1000.f;
        const auto duration =
            milliseconds >= 1.f && double(milliseconds) <= INT32_MAX ? static_cast<std::uint32_t>(milliseconds) : 0u;
        output = WorldWeatherClockSource{
            minutes, duration, fields[end_policy_slot], minutes_slot, end_policy_slot, compact_mp};
        return true;
    }

    bool read_world_precipitation_knots(const fastfile::PackageGraph &graph,
        fastfile::zone::View curve,
        std::size_t channel_index,
        asset::SceneWeatherRainInterpolation cubic_interpolation,
        std::vector<asset::SceneWeatherRainKnot> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        output.clear();
        const auto *profile = graph.model_layouts(curve, failure);
        if (!profile) {
            return false;
        }
        const auto *layout = profile->features.root_for_extent(256, curve.size);
        if (!layout) {
            failure = {"unsupported_layout", "FF25 weather curve has no layout for its source"};
            return false;
        }
        const auto &groups = *layout->child("curve_groups");
        const auto &group_rows = *groups.element->child("rows");
        const auto &channel = *group_rows.element;
        const auto &index_field = *channel.child("field_00");
        const auto &value_field = *channel.child("field_10");
        std::optional<ff::zone::View> channels, indices, values;
        if (!graph.resolve(curve, groups.offset + group_rows.offset, channels, failure)) {
            return false;
        }
        if (!channels) {
            return true;
        }
        ff::ByteSpan channel_bytes;
        if (!graph.bytes(*channels, channel_bytes, failure)) {
            return false;
        }
        const auto channel_bytes_per_record = channel.wire.size;
        if (channel_index >= channel_bytes.size() / channel_bytes_per_record) {
            return true;
        }
        const auto offset = channel_index * channel_bytes_per_record;
        const std::size_t count = channel_bytes[offset + index_field.count_offset];
        if (count == 0) {
            return true;
        }
        if (!graph.resolve(*channels, offset + index_field.offset, indices, failure) ||
            !graph.resolve(*channels, offset + value_field.offset, values, failure)) {
            return false;
        }
        if (!indices || !values) {
            return true;
        }
        ff::ByteSpan index_bytes, value_bytes;
        if (!graph.bytes(*indices, index_bytes, failure) || !graph.bytes(*values, value_bytes, failure)) {
            return false;
        }
        if (index_bytes.size() != count * index_field.stride) {
            return true;
        }
        const auto index_position = channel.constants.at("first_index_word");
        const auto kind_position = channel.constants.at("second_index_word");
        const auto &pair = profile->features.records.at("WeatherCurvePair").wire;
        const auto &polynomial = profile->features.records.at("WeatherCurvePolynomial").wire;
        std::vector<asset::SceneWeatherRainKnot> knots;
        knots.reserve(count);
        using Interpolation = asset::SceneWeatherRainInterpolation;
        for (std::size_t i = 0; i < count; ++i) {
            const auto index = i * index_field.stride;
            const auto knot = ff::zone::decode<std::uint32_t>(index_bytes.subspan(index + index_position, 4));
            const auto kind = ff::zone::decode<std::uint32_t>(index_bytes.subspan(index + kind_position, 4));
            const bool segment_has_polynomial = i + 1 < count && (kind == 3 || kind == 4);
            const auto &sample = segment_has_polynomial ? polynomial : pair;
            const auto bytes_needed = sample.size;
            if ((i + 1 < count && (kind < 1 || kind > 4)) || knot > value_bytes.size() ||
                value_bytes.size() - knot < bytes_needed) {
                return true;
            }
            const auto data = value_bytes.subspan(knot, bytes_needed);
            asset::SceneWeatherRainKnot value;
            value.phase = ff::zone::decode<float>(data.subspan(sample.at("phase"), 4));
            value.value = ff::zone::decode<float>(data.subspan(sample.at("value"), 4));
            if (!std::isfinite(value.phase) || !std::isfinite(value.value) ||
                (!knots.empty() && knots.back().phase >= value.phase)) {
                return true;
            }
            if (kind == 2) {
                value.interpolation = Interpolation::step;
            }
            if (segment_has_polynomial) {
                value.interpolation = cubic_interpolation;
                std::size_t coefficient_index = 0;
                for (const auto name : {"cubic", "quadratic", "linear", "constant"}) {
                    const auto coefficient = ff::zone::decode<float>(data.subspan(sample.at(name), 4));
                    if (!std::isfinite(coefficient)) {
                        return true;
                    }
                    value.polynomial[coefficient_index++] = coefficient;
                }
            }
            knots.push_back(value);
        }
        output = std::move(knots);
        return true;
    }

    bool read_world_primary_precipitation(const fastfile::PackageGraph &graph,
        fastfile::zone::View state,
        fastfile::ByteSpan fields,
        std::optional<WorldPrimaryPrecipitation> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        output.reset();
        const auto *state_layout = world_weather_state_layout(graph, state, failure);
        if (!state_layout) {
            return false;
        }
        const auto &descriptor = *state_layout->child("weather_descriptor");
        const auto &weather = *descriptor.element->child("weather");
        // 当前 MP 0ae5dc30 读取原索引，0ae5b780 经 WeatherState +0xf0 选择 Weather。
        const auto index_slot = descriptor.offset + descriptor.element->wire.at("primary_index");
        const auto index = ff::zone::decode<std::uint16_t>(fields.subspan(index_slot, 2));
        if (index == descriptor.element->constants.at("empty_primary_index")) {
            return true;
        }
        const auto count = ff::zone::decode<std::uint16_t>(fields.subspan(descriptor.offset + weather.count_offset, 2));
        std::optional<ff::zone::View> table, selected;
        if (!graph.resolve(state, descriptor.offset + weather.offset, table, failure)) {
            return false;
        }
        if (!table || table->size != std::size_t(count) * weather.stride || index >= count) {
            failure = {"invalid_content", "FF25 WeatherState primary precipitation index is outside its original table"};
            return false;
        }
        const auto &weather_slot = *weather.element->child("weather");
        if (!graph.asset_field(*table,
                std::size_t(index) * weather.stride + weather_slot.offset,
                weather_slot.kind,
                selected,
                failure)) {
            return false;
        }
        if (!selected) {
            failure = {"missing_dependency", "FF25 WeatherState primary precipitation slot has no bound Weather"};
            return false;
        }
        ff::ByteSpan bytes;
        if (!graph.bytes(*selected, bytes, failure)) {
            return false;
        }
        const auto *profile = graph.model_layouts(*selected, failure);
        if (!profile) {
            return false;
        }
        const auto *layout = profile->features.root_for_extent(weather_slot.kind, bytes.size());
        if (!layout || layout->constants.at("legacy_surface")) {
            failure = {"unsupported_layout", "FF25 MP primary precipitation Weather has an unsupported layout"};
            return false;
        }
        const auto &groups = *layout->child("curve_groups");
        const auto transform_slot = groups.offset + groups.element->wire.at("byte_0a");
        WorldPrimaryPrecipitation result{
            .index = index,
            .native_key = ff::zone::decode<std::uint64_t>(bytes.subspan(layout->wire.at("registered_asset_key"), 8)),
            .author_enabled = bytes[layout->wire.at("author_enabled")] == layout->constants.at("author_enabled_value"),
            .mode = bytes[layout->wire.at("mode")],
            .selection_mask = ff::zone::decode<std::uint32_t>(bytes.subspan(layout->wire.at("selection_mask"), 4)),
            .query_scale = ff::zone::decode<float>(bytes.subspan(layout->wire.at("query_scale"), 4)),
            .value_transform = bytes[transform_slot],
            .channels = {},
        };
        // 0ae5b502–0ae5b55d 分别取样通道 0 和 1。0b5005ba 的额外变换由描述符 +0xa 决定。
        for (std::size_t channel = 0; channel < result.channels.size(); ++channel) {
            if (!read_world_precipitation_knots(graph,
                    *selected,
                    channel,
                    asset::SceneWeatherRainInterpolation::cubic_segment,
                    result.channels[channel],
                    failure)) {
                return false;
            }
        }
        output = std::move(result);
        return true;
    }

    bool read_world_region_rain(const fastfile::PackageGraph &graph,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        fastfile::ByteSpan row_fields,
        fastfile::zone::View state,
        const WorldWeatherClockSource &clock,
        std::vector<WorldWeatherRegionRain> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        output.clear();
        if (!layout.constants.at("nearest_puddle_page") || !clock.compact_mp || clock.milliseconds == 0) {
            return true;
        }
        const auto &volume_descriptors = *layout.child("rows_28");
        const auto &weather_indices = *layout.child("rows_50");
        const auto &rain_indices = *layout.child("rows_80");
        const auto &rain_groups = *layout.child("rows_88");
        const auto &group_layout = *rain_groups.element;
        const auto &group_image = *group_layout.child("image");
        const auto &group_weather = *layout.child("weather_volume");
        const auto absent_image = layout.constants.at("absent_image_index");
        const auto absent_rain = layout.constants.at("absent_rain_group");
        const auto volume_count = world_weather_volume_count(layout, row_fields);
        const auto group_count =
            ff::zone::decode<std::uint16_t>(row_fields.subspan(rain_groups.count_offset, rain_groups.count_width));
        if (volume_count == 0 || group_count == 0) {
            return true;
        }

        ff::ByteSpan state_fields;
        if (!graph.bytes(state, state_fields, failure)) {
            return false;
        }
        const auto *state_layout = world_weather_state_layout(graph, state, failure);
        if (!state_layout) {
            return false;
        }
        const auto &descriptor = *state_layout->child("weather_descriptor");
        const auto &weather = *descriptor.element->child("weather");
        const auto &weather_slot = *weather.element->child("weather");
        const auto cache_count =
            ff::zone::decode<std::uint16_t>(state_fields.subspan(descriptor.offset + weather.count_offset, 2));
        std::optional<ff::zone::View> cache_indices, group_indices, groups, cache, descriptors;
        if (!graph.resolve(rows, row_offset + volume_descriptors.offset, descriptors, failure) ||
            !graph.resolve(rows, row_offset + weather_indices.offset, cache_indices, failure) ||
            !graph.resolve(rows, row_offset + rain_indices.offset, group_indices, failure) ||
            !graph.resolve(rows, row_offset + rain_groups.offset, groups, failure) ||
            !graph.resolve(state, descriptor.offset + weather.offset, cache, failure)) {
            return false;
        }
        // MP 01ced8a3–01cedb72 读取两个按体计数的索引表和独立的 40 字节累计组。
        const auto group_stride = rain_groups.stride;
        if (!cache_indices || cache_indices->size != std::size_t(volume_count) * weather_indices.stride ||
            !group_indices || group_indices->size != std::size_t(volume_count) * rain_indices.stride || !groups ||
            groups->size != std::size_t(group_count) * group_stride || !cache ||
            cache->size != std::size_t(cache_count) * weather.stride) {
            failure = {"invalid_content", "FF25 regional precipitation tables differ from the original extents"};
            return false;
        }

        ff::ByteSpan cache_index_bytes, group_index_bytes, group_bytes, descriptor_bytes;
        if (!graph.bytes(*cache_indices, cache_index_bytes, failure) ||
            !graph.bytes(*group_indices, group_index_bytes, failure) ||
            !graph.bytes(*groups, group_bytes, failure) ||
            (descriptors && !graph.bytes(*descriptors, descriptor_bytes, failure))) {
            return false;
        }
        // MP 0879cd3a–0879cdd8：截断到毫秒的时长、每相位步的秒数及降雨蒸发参数。
        constexpr float one_step = 1.f / static_cast<float>(asset::SceneWeatherRegionRain::steps);
        const float seconds_per_step = std::max(float(clock.milliseconds) / 1000.f, 1.f) * one_step;
        const auto drying_rate = ff::zone::decode<float>(state_fields.subspan(state_layout->wire.at("drying_rate"), 4));
        const float drying = 0.01f * drying_rate * seconds_per_step;
        if (!std::isfinite(drying)) {
            failure = {"invalid_content", "FF25 regional rain has a nonfinite drying rate"};
            return false;
        }

        std::vector<WorldWeatherRegionRain> result;
        for (std::uint16_t volume = 0; volume < volume_count; ++volume) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto group_index =
                ff::zone::decode<std::uint16_t>(group_index_bytes.subspan(volume * rain_indices.stride, 2));
            if (group_index == absent_rain) {
                continue;
            }
            const auto cache_index =
                ff::zone::decode<std::uint16_t>(cache_index_bytes.subspan(volume * weather_indices.stride, 2));
            if (group_index >= group_count || cache_index >= cache_count) {
                failure = {"invalid_content", "FF25 regional rain index is outside its original table"};
                return false;
            }
            const auto group_offset = std::size_t(group_index) * group_stride;
            std::optional<ff::zone::View> rain_source, accumulation_source;
            if (!graph.asset_field(*cache,
                    std::size_t(cache_index) * weather.stride + weather_slot.offset,
                    weather_slot.kind,
                    rain_source,
                    failure) ||
                !graph.asset_field(*groups,
                    group_offset + group_layout.wire.at("weather"),
                    group_weather.kind,
                    accumulation_source,
                    failure)) {
                return false;
            }
            if (!rain_source || !accumulation_source) {
                failure = {"missing_dependency", "FF25 regional rain references an unbound Weather"};
                return false;
            }
            ff::ByteSpan rain_fields, accumulation_fields;
            if (!graph.bytes(*rain_source, rain_fields, failure) ||
                !graph.bytes(*accumulation_source, accumulation_fields, failure)) {
                return false;
            }
            const auto *rain_profile = graph.model_layouts(*rain_source, failure);
            const auto *accumulation_profile = graph.model_layouts(*accumulation_source, failure);
            if (!rain_profile || !accumulation_profile) {
                return false;
            }
            const auto *rain_layout = rain_profile->features.root_for_extent(weather_slot.kind, rain_fields.size());
            const auto *accumulation_layout =
                accumulation_profile->features.root_for_extent(weather_slot.kind, accumulation_fields.size());
            if (!rain_layout || !accumulation_layout || rain_layout->constants.at("legacy_surface") ||
                accumulation_layout->constants.at("legacy_surface")) {
                failure = {"unsupported_layout", "FF25 regional rain uses an unverified Weather layout"};
                return false;
            }
            if (accumulation_fields[accumulation_layout->wire.at("mode")] != 1) {
                // MP 0879d091 把模式 2 写入独立帧槽。降雨只读取模式 1。
                continue;
            }
            const auto unrestricted_sample = [](const FeatureRecord &layout, ff::ByteSpan fields) {
                const auto &groups = *layout.child("curve_groups");
                const auto transform = groups.offset + groups.element->wire.at("byte_0a");
                const auto mask = ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("selection_mask"), 4));
                return (mask & 0xffu) == 0xffu && fields[transform] != 1;
            };
            const bool rain_enabled = rain_fields[rain_layout->wire.at("author_enabled")] ==
                rain_layout->constants.at("author_enabled_value");
            const bool accumulation_enabled = accumulation_fields[accumulation_layout->wire.at("author_enabled")] ==
                accumulation_layout->constants.at("author_enabled_value");
            if ((rain_enabled && !unrestricted_sample(*rain_layout, rain_fields)) ||
                (accumulation_enabled && !unrestricted_sample(*accumulation_layout, accumulation_fields))) {
                failure = {"unsupported_layout", "FF25 regional rain requires an unverified curve transform or mode mask"};
                return false;
            }

            WorldWeatherRegionRain region{*rain_source, *accumulation_source, {}};
            region.rain.volume = volume;
            region.rain.cache_index = cache_index;
            region.rain.accumulation_index = group_index;
            const auto descriptor_stride = volume_descriptors.stride;
            if (volume_descriptors.element &&
                descriptor_bytes.size() == std::size_t(volume_count) * descriptor_stride) {
                const auto fields = descriptor_bytes.subspan(std::size_t(volume) * descriptor_stride, descriptor_stride);
                const auto volume_descriptor = world_weather_volume_descriptor(*volume_descriptors.element, fields);
                const auto layer_flags = volume_descriptor.header_word & 7u;
                const auto first_mask = static_cast<std::uint16_t>(volume_descriptor.image_indices[0]);
                const auto base_wetness = volume_descriptor.auxiliary_amounts[1];
                const auto puddle_amount = volume_descriptor.auxiliary_amounts[2];
                const bool needs_first_projection =
                    (volume_descriptor.channel_mask & 4u) != 0 && first_mask != absent_image && base_wetness != 0.f;
                if (!needs_first_projection) {
                    auto &page = region.rain.nearest_page.emplace(
                        asset::SceneWeatherRegionRain::NearestPage{layer_flags, base_wetness, puddle_amount});
                    const auto group_mask_slot = group_offset + group_image.offset;
                    const auto group_mask = ff::zone::decode<std::uint64_t>(group_bytes.subspan(group_mask_slot, 8));
                    const auto border = volume_descriptor.rain_projection_border;
                    // MP 087a7eb0–087a7eea：无组图像时沿原白图回退，仍使用原越界红值。
                    if (group_mask != 0 &&
                        !graph.asset_field(
                            *groups, group_mask_slot, group_image.kind, region.precipitation_image, failure)) {
                        return false;
                    }
                    if (group_mask != 0 && !region.precipitation_image) {
                        failure = {"dependency_unresolved", "FF25 regional rain group Image is declared but unbound"};
                        return false;
                    }
                    if (region.precipitation_image || border != 1.f) {
                        page.precipitation_projection.emplace(
                            asset::SceneWeatherRegionRain::Projection{volume_descriptor.rain_projection_extent,
                                volume_descriptor.rain_projection_scale,
                                volume_descriptor.rain_projection_offset,
                                border});
                        if (!page.precipitation_projection->valid()) {
                            failure = {"invalid_content", "FF25 regional rain has nonfinite precipitation projection values"};
                            return false;
                        }
                    }
                }
            }
            constexpr auto cubic = asset::SceneWeatherRainInterpolation::cubic_segment;
            if (rain_enabled &&
                !read_world_precipitation_knots(graph, *rain_source, 0, cubic, region.rain.rain_knots, failure)) {
                return false;
            }

            const auto initial_amount =
                ff::zone::decode<float>(group_bytes.subspan(group_offset + group_layout.wire.at("initial_amount"), 4));
            const auto initial_phase =
                ff::zone::decode<float>(group_bytes.subspan(group_offset + group_layout.wire.at("initial_phase"), 4));
            const auto rate =
                ff::zone::decode<float>(accumulation_fields.subspan(accumulation_layout->wire.at("query_scale"), 4));
            if (accumulation_enabled) {
                if (initial_amount != 0.f || initial_phase != std::numeric_limits<float>::max() ||
                    !std::isfinite(rate)) {
                    failure = {"unsupported_layout", "FF25 regional rain initial accumulation is unverified"};
                    return false;
                }
                std::vector<asset::SceneWeatherRainKnot> accumulation_knots;
                if (*rain_source == *accumulation_source) {
                    accumulation_knots = region.rain.rain_knots;
                } else if (!read_world_precipitation_knots(
                               graph, *accumulation_source, 0, cubic, accumulation_knots, failure)) {
                    return false;
                }
                // MP 087a655d–087a6734：重置时独立准备前后两样本，首次推进后才逐步钳制。
                const float gain = (seconds_per_step * rate) * 0.01f;
                if (!std::isfinite(gain)) {
                    failure = {"invalid_content", "FF25 regional rain gain is outside the finite range"};
                    return false;
                }
                for (std::size_t step = 0; step < region.rain.accumulation.size(); ++step) {
                    const float increment = gain * asset::sample_scene_weather_rain(accumulation_knots, float(step) * one_step);
                    const float amount = increment + (step >= 2 ? region.rain.accumulation[step - 1] : 0.f);
                    const float drained = amount > 0.f ? amount - drying : amount;
                    region.rain.accumulation[step] = step >= 2 ? std::clamp(drained, 0.f, 1.f) : drained;
                }
            }
            result.push_back(std::move(region));
        }
        output = std::move(result);
        return true;
    }

    bool read_world_environment_regions(const fastfile::PackageGraph &graph,
        const WorldEnvironmentPresets &source,
        const FeatureField &layout,
        fastfile::ByteSpan &output,
        diagnostics::Failure &failure) {
        fastfile::ByteSpan owner;
        if (!graph.bytes(source.owner, owner, failure)) {
            return false;
        }
        const auto count =
            fastfile::zone::decode<std::uint16_t>(owner.subspan(layout.count_offset, layout.count_width));
        output = {};
        if (!count) {
            return true;
        }
        std::optional<fastfile::zone::View> table;
        if (!graph.resolve(source.owner, layout.offset, table, failure)) {
            return false;
        }
        if (!table || table->size != std::size_t(count) * layout.stride) {
            failure = {"invalid_content", "FF25 environment region table does not match its declared count"};
            return false;
        }
        return graph.bytes(*table, output, failure);
    }

    bool read_world_environment_spatial_tables(const fastfile::PackageGraph &graph,
        const WorldEnvironmentPresets &source,
        WorldEnvironmentSpatialTables &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        ff::ByteSpan owner;
        if (!graph.bytes(source.owner, owner, failure)) {
            return false;
        }
        const auto &layout = *source.layout;
        const auto &cells_field = *layout.child("spatial_cells");
        const auto &indices_field = *layout.child("spatial_indices");
        const auto &shapes_field = *layout.child("spatial_shapes");
        const auto &auxiliaries_field = *layout.child("spatial_auxiliaries");
        WorldEnvironmentSpatialTables spatial{.cell_bytes = cells_field.stride,
            .index_bytes = indices_field.stride,
            .shape_bytes = shapes_field.stride,
            .auxiliary_bytes = auxiliaries_field.stride,
            .grid_offset = layout.constants.at("grid_start")};
        const std::array<std::string_view, 3> axes{"grid_x", "grid_y", "grid_z"};
        for (std::size_t axis = 0; axis < axes.size(); ++axis) {
            const auto extent = layout.constants.find(axes[axis])->second;
            if (!extent || extent > UINT16_MAX || spatial.index_bytes != sizeof(std::uint16_t)) {
                failure = {"invalid_content", "FF25 environment spatial grid has incompatible source dimensions"};
                return false;
            }
            spatial.grid_extent[axis] = static_cast<std::uint16_t>(extent);
        }
        const auto table = [&](const FeatureField &field, std::uint32_t count, ff::ByteSpan &rows) {
            if (!count) {
                return true;
            }
            std::optional<ff::zone::View> reference;
            if (!graph.resolve(source.owner, field.offset, reference, failure)) {
                return false;
            }
            if (!reference || reference->size != std::uint64_t(count) * field.stride) {
                failure = {"invalid_content", "FF25 environment spatial table does not match its declared count"};
                return false;
            }
            return graph.bytes(*reference, rows, failure);
        };
        // MP 01ea3d07–01ea3f56 / SP 01e79447–01e79696 按四项原盘面计数加载独立表。
        const auto cells =
            ff::zone::decode<std::uint16_t>(owner.subspan(cells_field.count_offset, cells_field.count_width));
        const auto count = [&](const FeatureField &field) {
            return ff::zone::decode<std::uint32_t>(owner.subspan(field.count_offset, field.count_width));
        };
        if (!table(cells_field, cells, spatial.cells) || !table(indices_field, count(indices_field), spatial.indices) ||
            !table(shapes_field, count(shapes_field), spatial.shapes) ||
            !table(auxiliaries_field, count(auxiliaries_field), spatial.auxiliaries)) {
            return false;
        }
        // MP 085e1087 / SP 08460d97 从同一内联网格读取单元索引。
        if (cells > 1) {
            const auto bytes = std::size_t(spatial.grid_extent[0]) * spatial.grid_extent[1] * spatial.grid_extent[2] *
                spatial.index_bytes;
            if (spatial.grid_offset > owner.size() || bytes > owner.size() - spatial.grid_offset) {
                failure = {"invalid_content", "FF25 environment spatial grid exceeds its source"};
                return false;
            }
            spatial.grid = owner.subspan(spatial.grid_offset, bytes);
        }
        output = spatial;
        return true;
    }

    bool read_reference_cloud_directional_gain(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        WorldCloudGainReference &output,
        diagnostics::Failure &failure) {
        std::optional<WorldEnvironmentPresets> source;
        if (!read_world_environment_presets(graph, world, source, failure)) {
            return false;
        }
        if (!source || !(source->flags & source->layout->constants.at("cloud_mode_enabled")) ||
            source->mode_count == 0) {
            output = {};
            return true;
        }
        if (!source->rows || source->mode_count != source->row_count) {
            failure = {"invalid_content", "FF25 enabled cloud preset counts differ"};
            return false;
        }
        fastfile::ByteSpan bytes, owner;
        if (!graph.bytes(*source->rows, bytes, failure) || !graph.bytes(source->owner, owner, failure)) {
            return false;
        }
        // MP 085df882 / SP 0845f622 初始化首槽权重为 1，其他回退及脚本覆盖权重为 0。
        // MP 085dfb9c / SP 0845f93c 初始化动态区域实例数为零。此处冻结同一无脚本参考帧。
        const auto base =
            fastfile::zone::decode<std::uint16_t>(owner.subspan(source->layout->wire.at("mode_8_routes"), 2));
        if (base >= source->row_count) {
            failure = {"invalid_content", "FF25 cloud reference preset route is outside the original table"};
            return false;
        }
        const auto gain_at = [&](std::uint32_t index) {
            return fastfile::zone::decode<float>(
                bytes.subspan(std::size_t(index) * source->row_bytes + source->gain_layout->wire.at("cloud_gain"), 4));
        };
        const float gain = gain_at(base);
        bool uniform = true;
        for (std::uint32_t row = 0; row < source->row_count; ++row) {
            const float lane = gain_at(row);
            if (!std::isfinite(lane) || lane < 0) {
                failure = {
                    "invalid_content", "FF25 cloud directional preset gain is outside its finite nonnegative range"};
                return false;
            }
            uniform = uniform && lane == gain;
        }
        bool spatial = false;
        if (!uniform) {
            // MP 085dedc5–085dee86 及 SP 0845eb75–0845ec36 将普通空间权重归一后分配同一基态权重。
            // MP 085dea7f–085deab8 及 SP 0845e82f–0845e868 在普通模式 8 将第二种全局表全清零。
            // 可发光的源行只要指向同一倍率，区域形状和相机位置都不能改变这一路径的混合结果。
            for (const auto name : {world_environment_regions.front(), world_environment_regions.back()}) {
                const auto &layout = *source->layout->child(name);
                const auto &wire = layout.element->wire;
                fastfile::ByteSpan rows;
                if (!read_world_environment_regions(graph, *source, layout, rows, failure)) {
                    return false;
                }
                for (std::size_t at = 0; at < rows.size(); at += layout.stride) {
                    const auto row = rows.subspan(at, layout.stride);
                    // 参考帧只有第一个基态位有效，原程序仅重映射正权重的区域行。
                    if (!(fastfile::zone::decode<std::uint64_t>(row.subspan(wire.at("flags"), 8)) & 1)) {
                        continue;
                    }
                    const auto coefficient = fastfile::zone::decode<float>(row.subspan(wire.at("weight"), 4));
                    if (!std::isfinite(coefficient)) {
                        failure = {"invalid_content", "FF25 cloud regional preset coefficient is not finite"};
                        return false;
                    }
                    if (coefficient <= 0.f) {
                        continue;
                    }
                    const auto route = fastfile::zone::decode<std::uint16_t>(row.subspan(wire.at("preset_index"), 2));
                    if (route >= source->row_count) {
                        failure = {"invalid_content", "FF25 cloud regional preset route is outside the original table"};
                        return false;
                    }
                    spatial = spatial || gain_at(route) != gain;
                }
            }
        }
        output = {gain, spatial};
        return true;
    }

    bool read_spatial_cloud_directional_gain(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        const asset::AssetRef &reference,
        float fallback_gain,
        asset::SceneCloudGainField &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        std::optional<WorldEnvironmentPresets> source;
        if (!read_world_environment_presets(graph, world, source, failure)) {
            return false;
        }
        if (!source || !source->rows) {
            failure = {"missing_dependency", "FF25 cloud spatial gain has no bound World preset source"};
            return false;
        }
        const auto &layout = *source->layout;
        const auto &global = *layout.child(world_environment_regions.front());
        const auto &local = *layout.child(world_environment_regions.back());
        const auto &shape_layout = layout.child("spatial_shapes")->element->wire;
        const auto &auxiliary_layout = layout.child("spatial_auxiliaries")->element->wire;
        const auto &cell_layout = layout.child("spatial_cells")->element->wire;
        WorldEnvironmentSpatialTables spatial;
        ff::ByteSpan owner, gains, global_regions, local_regions;
        if (!read_world_environment_spatial_tables(graph, *source, spatial, failure) ||
            !graph.bytes(source->owner, owner, failure) || !graph.bytes(*source->rows, gains, failure) ||
            !read_world_environment_regions(graph, *source, global, global_regions, failure) ||
            !read_world_environment_regions(graph, *source, local, local_regions, failure)) {
            return false;
        }
        asset::SceneCloudGainField result;
        result.source = reference;
        result.fallback_gain = fallback_gain;
        const auto read_float = [](ff::ByteSpan row, std::size_t offset) {
            return ff::zone::decode<float>(row.subspan(offset, 4));
        };
        const auto read_vector = [&](ff::ByteSpan row, std::size_t offset, auto &vector) {
            for (std::size_t lane = 0; lane < vector.size(); ++lane) {
                vector[lane] = read_float(row, offset + lane * 4);
            }
        };
        // MP 085eb730 / SP 0846b250 从同样的四种原形状和附加定向盒计算相机权重。
        for (std::size_t offset = 0; offset < spatial.shapes.size(); offset += spatial.shape_bytes) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = spatial.shapes.subspan(offset, spatial.shape_bytes);
            asset::SceneCloudBlendShape shape;
            const auto kind = row[shape_layout.at("kind")];
            if (kind == 0) {
                for (std::size_t plane = 0; plane < shape.planes.size(); ++plane) {
                    read_vector(row, shape_layout.at("planes") + plane * 16, shape.planes[plane]);
                }
                read_vector(row, shape_layout.at("plane_scales"), shape.plane_scales);
            } else if (kind <= 3) {
                auto &sphere = shape.sphere.emplace();
                read_vector(row, shape_layout.at("sphere_center"), sphere.center);
                sphere.squared_radius = read_float(row, shape_layout.at("squared_radius"));
                sphere.distance_scale = read_float(row, shape_layout.at("distance_scale"));
                sphere.distance_offset = read_float(row, shape_layout.at("distance_offset"));
                sphere.fixed_direction = kind >= 2;
                sphere.view_direction = kind == 3;
                if (sphere.fixed_direction) {
                    read_vector(row, shape_layout.at("direction"), sphere.direction);
                    sphere.direction_scale = read_float(row, shape_layout.at("direction_scale"));
                    sphere.direction_offset = read_float(row, shape_layout.at("direction_offset"));
                }
            }
            const auto auxiliary_range =
                ff::zone::decode<std::uint32_t>(row.subspan(shape_layout.at("auxiliary_range"), 4));
            const auto auxiliary_count = auxiliary_range & 0xff;
            const auto auxiliary_first = auxiliary_range >> 8;
            if (kind <= 3 && auxiliary_count) {
                if ((std::uint64_t(auxiliary_first) + auxiliary_count) * spatial.auxiliary_bytes >
                    spatial.auxiliaries.size()) {
                    failure = {
                        "invalid_content", "FF25 cloud spatial shape refers beyond its authored auxiliary table"};
                    return false;
                }
                for (std::uint32_t index = 0; index < auxiliary_count; ++index) {
                    const auto box = spatial.auxiliaries.subspan(
                        std::size_t(auxiliary_first + index) * spatial.auxiliary_bytes, spatial.auxiliary_bytes);
                    auto &input = shape.exclusions.emplace_back();
                    for (std::size_t axis = 0; axis < input.axes.size(); ++axis) {
                        read_vector(box, auxiliary_layout.at("axes") + axis * 12, input.axes[axis]);
                    }
                    read_vector(box, auxiliary_layout.at("center"), input.center);
                    read_vector(box, auxiliary_layout.at("half_extent"), input.half_extent);
                    read_vector(box, auxiliary_layout.at("negative_scale"), input.negative_scale);
                    read_vector(box, auxiliary_layout.at("positive_scale"), input.positive_scale);
                }
            }
            result.shapes.push_back(std::move(shape));
        }
        // MP 085de693–085de6a4 / SP 0845e443–0845e454 依区域高位选择空间形状。
        const auto regions =
            [&](ff::ByteSpan rows, const FeatureField &field, std::vector<asset::SceneCloudBlendRegion> &destination) {
            const auto &wire = field.element->wire;
            for (std::size_t offset = 0; offset < rows.size(); offset += field.stride) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = rows.subspan(offset, field.stride);
                const auto flags = ff::zone::decode<std::uint64_t>(row.subspan(wire.at("flags"), 8));
                asset::SceneCloudBlendRegion region;
                region.shape = static_cast<std::uint32_t>(flags >> 48);
                region.priority = static_cast<std::uint32_t>((flags >> 42) & 3);
                region.gain = fallback_gain;
                if (flags & 1) {
                    const auto weight = read_float(row, wire.at("weight"));
                    if (!std::isfinite(weight)) {
                        failure = {"invalid_content", "FF25 ordinary cloud spatial region weight is not finite"};
                        return false;
                    }
                    if (weight > 0.f) {
                        const auto route = ff::zone::decode<std::uint16_t>(row.subspan(wire.at("preset_index"), 2));
                        if (route >= source->row_count || region.shape >= result.shapes.size()) {
                            failure = {"invalid_content",
                                "FF25 ordinary cloud spatial row selects an unavailable shape or preset"};
                            return false;
                        }
                        region.weight = weight;
                        region.gain = read_float(
                            gains, std::size_t(route) * source->row_bytes + source->gain_layout->wire.at("cloud_gain"));
                    }
                }
                if (region.shape >= result.shapes.size()) {
                    region.shape = 0;
                }
                destination.push_back(region);
            }
            return true;
        };
        if (!regions(local_regions, local, result.local_regions) ||
            !regions(global_regions, global, result.global_regions)) {
            return false;
        }
        // MP 085e1132–085e1198 / SP 08460e42–08460ea8 无条件准备首张全局表的形状。
        std::vector<bool> global_shapes(result.shapes.size());
        for (std::size_t offset = 0; offset < global_regions.size(); offset += global.stride) {
            const auto shape = ff::zone::decode<std::uint16_t>(
                global_regions.subspan(offset + global.element->wire.at("flags") + 6, 2));
            if (shape >= global_shapes.size()) {
                failure = {"invalid_content", "FF25 cloud global region selects an unavailable shape"};
                return false;
            }
            global_shapes[shape] = true;
        }
        if (!spatial.grid.empty()) {
            result.grid_extent = spatial.grid_extent;
            read_vector(owner, layout.wire.at("grid_minimum"), result.minimum);
            read_vector(owner, layout.wire.at("grid_maximum"), result.maximum);
            for (std::size_t axis = 0; axis < 3; ++axis) {
                result.grid_origin[axis] =
                    ff::zone::decode<std::int32_t>(owner.subspan(layout.wire.at("grid_origin") + axis * 4, 4));
                result.grid_step[axis] =
                    ff::zone::decode<std::int32_t>(owner.subspan(layout.wire.at("grid_step") + axis * 4, 4));
            }
            for (std::size_t offset = 0; offset < spatial.grid.size(); offset += spatial.index_bytes) {
                result.grid.push_back(
                    ff::zone::decode<std::uint16_t>(spatial.grid.subspan(offset, spatial.index_bytes)));
            }
        }
        // MP 085e10cf–085e112b 与 SP 08460ddf–08460e3d 先读取空间形状序号；普通区域紧随其后。
        std::vector<std::size_t> last_shape_cell(result.shapes.size(), (std::numeric_limits<std::size_t>::max)());
        const auto shape_or_region_index = [&](std::uint64_t index) {
            return ff::zone::decode<std::uint16_t>(
                spatial.indices.subspan(static_cast<std::size_t>(index * spatial.index_bytes), spatial.index_bytes));
        };
        for (std::size_t offset = 0; offset < spatial.cells.size(); offset += spatial.cell_bytes) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto cell = spatial.cells.subspan(offset, spatial.cell_bytes);
            const auto first = ff::zone::decode<std::uint32_t>(cell.subspan(cell_layout.at("first_index"), 4));
            const auto shape_count = ff::zone::decode<std::uint16_t>(cell.subspan(cell_layout.at("shape_count"), 2));
            const auto count = ff::zone::decode<std::uint16_t>(cell.subspan(cell_layout.at("region_count"), 2));
            const auto start = std::uint64_t(first) + shape_count;
            if ((start + count) * spatial.index_bytes > spatial.indices.size()) {
                failure = {"invalid_content", "FF25 cloud spatial cell selects past its index table"};
                return false;
            }
            const auto cell_index = result.cells.size();
            for (std::uint32_t index = 0; index < shape_count; ++index) {
                const auto shape = shape_or_region_index(std::uint64_t(first) + index);
                if (shape >= last_shape_cell.size()) {
                    failure = {"invalid_content", "FF25 cloud spatial cell selects an unavailable shape"};
                    return false;
                }
                last_shape_cell[shape] = cell_index;
            }
            auto &destination = result.cells.emplace_back();
            for (std::uint32_t index = 0; index < count; ++index) {
                const auto region_index = shape_or_region_index(start + index);
                if (region_index >= result.local_regions.size()) {
                    failure = {"invalid_content", "FF25 cloud spatial cell selects an unavailable local region"};
                    return false;
                }
                const auto &region = result.local_regions[region_index];
                if (region.weight > 0.f && !global_shapes[region.shape] &&
                    last_shape_cell[region.shape] != cell_index) {
                    failure = {"invalid_content", "FF25 cloud local region has no shape prepared for its native cell"};
                    return false;
                }
                destination.push_back(region_index);
            }
        }
        if (!result.valid()) {
            failure = {"invalid_content", "FF25 ordinary cloud spatial gain source failed scene input validation"};
            return false;
        }
        output = std::move(result);
        return true;
    }

    namespace {
        using namespace geometry;
        diagnostics::Failure invalid(const char *key) {
            return {"invalid_content",
                localization::message("message.world-source.iw_ff25_world_source", {localization::message(key)})};
        }
        struct Shape {
            std::uint64_t vertices, lookups, tables;
            std::optional<std::uint64_t> packed;
        };
        bool shape(const WorldDrawSource &source,
            const std::optional<WorldDrawEvidenceLayout> &frozen,
            const WorldMeshEvidenceLayout &geometry,
            std::uint32_t selector,
            std::uint32_t zone,
            Shape &output,
            diagnostics::Failure &failure) {
            constexpr auto max_stride = iw_fastfile::RecordLayoutReader::max_size;
            if (source.kind == "transient_zone") {
                if (!source.zone_row || source.zone_slot != zone || selector != geometry.partition_source ||
                    zone >= geometry.partition_count) {
                    failure = invalid("message.world-source.transient_index_selector_or_row_differs");
                    return false;
                }
                const ByteSpan row = source.zone_row->bytes;
                const auto layout = frozen.value_or(legacy_world_draw_evidence_layout(source.kind, row.size()));
                if (layout.size != row.size() || !layout.vertex_stride || layout.vertex_stride > max_stride ||
                    !layout.table_stride || layout.table_stride > max_stride || !layout.packed_stride ||
                    layout.packed_stride > max_stride) {
                    failure = invalid("message.world-source.transient_index_selector_or_row_differs");
                    return false;
                }
                std::uint32_t vertices, lookups, tables, packed;
                if (!u32(row, layout.vertices, vertices, failure) || !u32(row, layout.lookups, lookups, failure) ||
                    !u32(row, layout.tables, tables, failure) ||
                    !u32(row, layout.packed_or_buffer_bytes, packed, failure)) {
                    return false;
                }
                output = {std::uint64_t(vertices) * layout.vertex_stride,
                    lookups,
                    std::uint64_t(tables) * layout.table_stride,
                    std::uint64_t(packed) * layout.packed_stride};
                return true;
            }
            if (source.kind == "resident_shared") {
                if (!source.shared_row || !source.slot || !source.declared_slots ||
                    selector == geometry.partition_source || *source.slot != selector ||
                    *source.slot >= *source.declared_slots) {
                    failure = invalid("message.world-source.resident_shared_index_selector_or_row_differs");
                    return false;
                }
                const ByteSpan row = source.shared_row->bytes;
                const auto layout = frozen.value_or(legacy_world_draw_evidence_layout(source.kind, row.size()));
                if (layout.size != row.size() || !std::has_single_bit(layout.alignment) ||
                    layout.alignment > max_stride || layout.lookup_stride < 2 || layout.lookup_stride > max_stride ||
                    !layout.inline_mask) {
                    failure = invalid("message.world-source.resident_shared_index_selector_or_row_differs");
                    return false;
                }
                std::uint32_t flags, lookups, vertices, bytes;
                if (!u32(row, layout.flags, flags, failure)) {
                    return false;
                }
                if (!(flags & layout.inline_mask)) {
                    failure = invalid("message.world-source.resident_shared_index_selector_or_row_differs");
                    return false;
                }
                if (!u32(row, layout.lookups, lookups, failure) || !u32(row, layout.vertices, vertices, failure) ||
                    !u32(row, layout.packed_or_buffer_bytes, bytes, failure)) {
                    return false;
                }
                const auto mask = std::uint64_t(layout.alignment) - 1;
                const auto start = ((std::uint64_t(lookups) * layout.lookup_stride + mask) & ~mask) +
                    ((std::uint64_t(vertices) + mask) & ~mask);
                if (start > bytes) {
                    failure = invalid("message.world-source.resident_shared_aligned_range_is_invalid");
                    return false;
                }
                output = {vertices, lookups, bytes - start, {}};
                return true;
            }
            failure = invalid("message.world-source.unknown_world_index_source");
            return false;
        }
        template<class A, class B> bool same_bits(const A &a, const B &b) {
            for (std::size_t n = 0; n < a.size(); ++n) {
                if (std::bit_cast<std::uint32_t>(a[n]) != std::bit_cast<std::uint32_t>(b[n])) {
                    return false;
                }
            }
            return true;
        }
        template<class T> bool unresolved(const WorldChannel<T> &channel, std::uint32_t offset) {
            return channel.state == "unresolved" && channel.offset == offset && channel.reason &&
                !channel.reason->empty();
        }
    }
    bool read_world_snapshot(
        const asset::ProviderPayload &payload, WorldSnapshot &output, diagnostics::Failure &failure) {
        if (payload.provider_id != "native" || payload.format != "ff25.world_mesh" || payload.version != 2) {
            failure = {"invalid_content", "Native world source payload format differs"};
            return false;
        }
        WorldSnapshot candidate;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = false,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(candidate, payload.bytes);
        if (error || error.count != payload.bytes.size()) {
            failure = {"invalid_content", "Invalid retained native world source payload"};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    bool validate_world_indices(
        const WorldSnapshot &snapshot, const asset::MeshData &mesh, diagnostics::Failure &operation_failure) {
        using namespace geometry;
        const ByteSpan row = snapshot.surface_row.bytes, ugb = snapshot.ugb_row.bytes;
        const auto &layout = world_mesh_evidence_layout(snapshot);
        constexpr auto max_stride = iw_fastfile::RecordLayoutReader::max_size;
        if (row.size() != layout.surface_size || ugb.size() != layout.draw_size || !layout.meshlet_stride ||
            layout.meshlet_stride > max_stride || layout.lookup_stride < 2 || layout.lookup_stride > max_stride ||
            layout.count_shift >= 32 || layout.direct_mode > 31) {
            operation_failure = invalid("message.world-source.index_surface_ugb_row_length_differs");
            return false;
        }
        const auto &source = snapshot.native_indices;
        std::uint16_t source_vertices, source_faces, source_tables;
        if (!u16(row, layout.vertex_count, source_vertices, operation_failure) ||
            !u16(row, layout.face_count, source_faces, operation_failure) ||
            !u16(row, layout.meshlet_count, source_tables, operation_failure)) {
            return false;
        }
        const auto vertices = std::size_t(source_vertices), faces = std::size_t(source_faces),
                   count = std::size_t(source_tables);
        if (!source.packed_bytes) {
            operation_failure = invalid("message.world-source.original_packed_source_is_not_materialized");
            return false;
        }
        if (!source.table_rows || !source.lookup_words || !source.zone_slot || !source.index_source ||
            !source.packed_source) {
            operation_failure = {"invalid_content", "Missing original world index source fields"};
            return false;
        }
        const ByteSpan tables = source.table_rows->bytes, lookup = source.lookup_words->bytes,
                       packed = source.packed_bytes->bytes;
        const auto zone = *source.zone_slot;
        std::uint32_t material, ugb_vertices, packed_offset, ugb_packed_offset, packed_size;
        if (!u32(row, layout.material_index, material, operation_failure) ||
            !u32(ugb, layout.draw_vertex_count, ugb_vertices, operation_failure) ||
            !u32(row, layout.packed_base, packed_offset, operation_failure) ||
            !u32(ugb, layout.packed_offset, ugb_packed_offset, operation_failure) ||
            !u32(ugb, layout.packed_bytes, packed_size, operation_failure)) {
            return false;
        }
        if (source.surface_index != mesh.surface_index || zone > UINT16_MAX || material != mesh.material_slot ||
            source.native_to_preview != std::array<std::uint32_t, 3>{0, 2, 1} || !vertices ||
            vertices != mesh.positions.size() || ugb_vertices != vertices || !faces || faces != mesh.triangles.size() ||
            !count || tables.size() != count * layout.meshlet_stride || packed_offset != ugb_packed_offset ||
            packed.size() != packed_size || lookup.size() % layout.lookup_stride) {
            operation_failure =
                invalid("message.world-source.packed_index_surface_counts_base_or_corner_policy_differs");
            return false;
        }
        std::uint16_t index_selector;
        std::uint32_t packed_selector, table_start, lookup_start_source;
        if (!u16(row, layout.index_source, index_selector, operation_failure) ||
            !u32(ugb, layout.vertex_source, packed_selector, operation_failure) ||
            !u32(row, layout.meshlet_base, table_start, operation_failure) ||
            !u32(row, layout.lookup_base, lookup_start_source, operation_failure)) {
            return false;
        }
        Shape index_shape, packed_shape;
        if (!shape(*source.index_source,
                snapshot.index_layout,
                layout,
                index_selector,
                zone,
                index_shape,
                operation_failure) ||
            !shape(*source.packed_source,
                snapshot.packed_layout,
                layout,
                packed_selector,
                zone,
                packed_shape,
                operation_failure)) {
            return false;
        }
        const auto lookup_count_total = lookup.size() / layout.lookup_stride;
        if (packed_shape.vertices != snapshot.vertex_buffer_bytes || !packed_shape.packed ||
            std::uint64_t(ugb_packed_offset) + packed.size() > *packed_shape.packed ||
            (std::uint64_t(table_start) + count) * layout.meshlet_stride > index_shape.tables ||
            std::uint64_t(lookup_start_source) + lookup_count_total > index_shape.lookups) {
            operation_failure = invalid("message.world-source.packed_index_source_array_range_is_invalid");
            return false;
        }
        for (std::size_t at = 0; at < lookup.size(); at += layout.lookup_stride) {
            std::uint16_t read_45;
            if (!u16(lookup, at, read_45, operation_failure)) {
                return false;
            }
            if (read_45 >= vertices) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.world-source.iw_ff25_world_source",
                        {qcodex::localization::message(
                            "message.world-source.packed_index_lookup_exceeds_source_vertices")})};
                return false;
            }
        }
        const auto bits = [&](std::size_t at, std::size_t size) {
            std::uint32_t v = 0;
            for (std::size_t bit = 0; bit < size; ++bit) {
                v |= std::uint32_t((packed[(at + bit) / 8] >> ((at + bit) % 8)) & 1) << bit;
            }
            return v;
        };
        std::size_t face_start = 0, lookup_start = 0, packed_start = 0;
        for (std::size_t n = 0; n < count; ++n) {
            const auto table = tables.subspan(n * layout.meshlet_stride, layout.meshlet_stride);
            std::uint32_t fw, lw, packed_format;
            if (!u32(table, layout.face_word, fw, operation_failure) ||
                !u32(table, layout.lookup_word, lw, operation_failure) ||
                !u32(table, layout.packed_format, packed_format, operation_failure)) {
                return false;
            }
            const auto face_count = std::size_t(fw >> layout.count_shift) + layout.count_bias;
            const auto lookup_count = std::size_t(lw >> layout.count_shift) + layout.count_bias;
            const auto delta = std::size_t(packed_format);
            const auto width = std::size_t(std::bit_width(lookup_count - 1));
            const bool direct = (delta & layout.direct_mode) != 0;
            bool condition_read_52 = static_cast<bool>(face_count > 64);
            if (!condition_read_52) {
                bool condition_read_51 = static_cast<bool>(lookup_count > 192);
                if (!condition_read_51) {
                    bool condition_read_50 = static_cast<bool>((fw & layout.first_mask) != face_start);
                    if (!condition_read_50) {
                        bool condition_read_49 = static_cast<bool>((lw & layout.first_mask) != lookup_start);
                        if (!condition_read_49) {
                            std::uint32_t read_47;
                            if (!u32(table, layout.table_packed_offset, read_47, operation_failure)) {
                                return false;
                            }
                            bool condition_read_48 = static_cast<bool>(read_47 != packed_start);
                            if (!condition_read_48) {
                                condition_read_48 = static_cast<bool>(face_start + face_count > faces ||
                                    lookup_start + lookup_count > lookup_count_total || delta > 31 || width > 8 ||
                                    (!direct && (delta < 1 || delta > width)));
                            }
                            condition_read_49 = static_cast<bool>(condition_read_48);
                        }
                        condition_read_50 = static_cast<bool>(condition_read_49);
                    }
                    condition_read_51 = static_cast<bool>(condition_read_50);
                }
                condition_read_52 = static_cast<bool>(condition_read_51);
            }
            if (condition_read_52) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.world-source.iw_ff25_world_source",
                        {qcodex::localization::message(
                            "message.world-source.192_entry_page_table_continuity_or_codec_is_invalid")})};
                return false;
            }

            const auto face_bits = direct ? width * 3 : width + delta * 2;
            const auto required = (face_count * face_bits + 31) / 32 * 4;
            if (packed_start > packed.size() || required > packed.size() - packed_start) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.world-source.iw_ff25_world_source",
                        {qcodex::localization::message("message.world-source.packed_group_exceeds_ugb_span")})};
                return false;
            }
            for (std::size_t f = 0; f < face_count; ++f) {
                const auto at = packed_start * 8 + f * face_bits;
                const auto first = static_cast<std::int32_t>(bits(at, width));
                std::array<std::int32_t, 3> local{first, first, first};
                for (std::size_t corner = 1; corner < 3; ++corner) {
                    if (direct) {
                        local[corner] = static_cast<std::int32_t>(bits(at + corner * width, width));
                    } else {
                        const auto code = bits(at + width + (corner - 1) * delta, delta);
                        const auto sign = 1u << (delta - 1);
                        if (code == sign) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                localization::message("message.world-source.iw_ff25_world_source",
                                    {qcodex::localization::message(
                                        "message.world-source.negative_zero_native_index_is_outside_decoded_domain")})};
                            return false;
                        }
                        const auto magnitude = static_cast<std::int32_t>(code & (sign - 1));
                        local[corner] = first + ((code & sign) ? -magnitude : magnitude);
                    }
                }
                std::array<std::uint32_t, 3> native;
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    if (local[corner] < 0 || std::size_t(local[corner]) >= lookup_count) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            localization::message("message.world-source.iw_ff25_world_source",
                                {qcodex::localization::message(
                                    "message.world-source.native_local_index_exceeds_original_lookup_page")})};
                        return false;
                    }
                    std::uint16_t read_53;
                    if (!u16(lookup,
                            (lookup_start + std::size_t(local[corner])) * layout.lookup_stride,
                            read_53,
                            operation_failure)) {
                        return false;
                    }
                    native[corner] = read_53;
                }
                if (native[0] == native[1] || native[0] == native[2] || native[1] == native[2] ||
                    mesh.triangles[face_start + f] != std::array<std::uint32_t, 3>{native[0], native[2], native[1]}) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        localization::message("message.world-source.iw_ff25_world_source",
                            {qcodex::localization::message(
                                "message.world-source.native_lookup_vertices_differ_from_actual_preview_triangle")})};
                    return false;
                }
            }
            face_start += face_count;
            lookup_start += lookup_count;
            packed_start += required;
        }
        // Original World contract permits an unconsumed packed tail and does not
        // impose the F0-only lookup-use or padding restrictions.
        if (face_start != faces || lookup_start != lookup_count_total) {
            operation_failure = diagnostics::Failure{"invalid_content",
                localization::message("message.world-source.iw_ff25_world_source",
                    {qcodex::localization::message("message.world-source.native_groups_do_not_cover_the_surface")})};
            return false;
        }

        return true;
    }
    bool validate_world_channels(
        const WorldSnapshot &snapshot, const asset::MeshData &mesh, diagnostics::Failure &failure) {
        using namespace geometry;
        const ByteSpan row = snapshot.surface_row.bytes, ugb = snapshot.ugb_row.bytes,
                       bounds = snapshot.bounds_row.bytes;
        const auto &layout = world_mesh_evidence_layout(snapshot);
        if (row.size() != layout.surface_size || ugb.size() != layout.draw_size ||
            bounds.size() != layout.bounds_size || layout.layer_frames > ugb.size() ||
            ugb.size() - layout.layer_frames < 3 * sizeof(std::uint32_t)) {
            failure = invalid("message.world-source.original_row_length_differs");
            return false;
        }
        std::uint16_t count;
        std::uint32_t ugb_layers, q_at, uv_at, color_at, source_vertices;
        if (!u16(row, layout.vertex_count, count, failure) || !u32(ugb, layout.vertex_layers, ugb_layers, failure) ||
            !u32(ugb, layout.qtangents, q_at, failure) || !u32(ugb, layout.uv, uv_at, failure) ||
            !u32(ugb, layout.colors, color_at, failure) ||
            !u32(ugb, layout.draw_vertex_count, source_vertices, failure)) {
            return false;
        }
        const auto layers = snapshot.source_uv_layers;
        const auto buffer = snapshot.vertex_buffer_bytes;
        if (!count || count != mesh.positions.size() || mesh.skin || layers != ugb_layers) {
            failure = invalid("message.world-source.world_vertex_count_structure_or_ugb_layer_count_differs");
            return false;
        }
        const auto range_ok = [&](std::uint32_t at, std::uint64_t stride) {
            return at <= buffer && count * stride <= buffer - at;
        };
        const auto &q = snapshot.qtangents;
        if (q.state == "decoded") {
            if (q.offset != q_at || !q.values || q.values->size() != count || !range_ok(q_at, 4) || !mesh.normals ||
                !mesh.tangents || mesh.normals->size() != count || mesh.tangents->size() != count) {
                failure = invalid("message.world-source.original_qtangent_range_or_mesh_channels_differ");
                return false;
            }
            for (std::size_t n = 0; n < count; ++n) {
                const auto [normal, tangent] = qtangent((*q.values)[n]);
                if (!same_bits(normal, (*mesh.normals)[n]) || !same_bits(tangent, (*mesh.tangents)[n])) {
                    failure = invalid("message.world-source.original_qtangent_differs_from_world_normals_tangents");
                    return false;
                }
            }
        } else if (!unresolved(q, q_at) || mesh.normals || mesh.tangents) {
            failure = invalid("message.world-source.original_qtangent_state_is_invalid");
            return false;
        }
        const auto &uv = snapshot.uv_layers;
        if (uv.state == "decoded") {
            if (layers < 1 || layers > 4 || uv.offset != uv_at || !uv.values || uv.values->size() != count ||
                !range_ok(uv_at, std::uint64_t(layers) * 8) || !mesh.primary_uvs() ||
                mesh.primary_uvs()->size() != count) {
                failure = invalid("message.world-source.original_world_uv_range_or_count_is_invalid");
                return false;
            }
            for (std::size_t n = 0; n < count; ++n) {
                const auto &vertex = (*uv.values)[n];
                if (vertex.size() != layers) {
                    failure = invalid("message.world-source.original_world_uv_layer_count_is_invalid");
                    return false;
                }
                for (const auto &layer : vertex) {
                    for (const auto lane : layer) {
                        if (!std::isfinite(std::bit_cast<float>(lane))) {
                            failure = invalid("message.world-source.original_world_float2_is_non_finite");
                            return false;
                        }
                    }
                }
                for (std::size_t lane = 0; lane < 2; ++lane) {
                    if (vertex[0][lane] != std::bit_cast<std::uint32_t>((*mesh.primary_uvs())[n][lane])) {
                        failure = invalid("message.world-source.original_world_float2_differs_from_primary_uv");
                        return false;
                    }
                }
            }
        } else if (!unresolved(uv, uv_at) || mesh.primary_uvs()) {
            failure = invalid("message.world-source.original_world_uv_state_is_invalid");
            return false;
        }
        const auto &color = snapshot.packed_colors;
        const bool decoded_color = color.state == "decoded" && color_at && color.offset == color_at && layers >= 1 &&
            layers <= 4 && color.values && color.values->size() == count && range_ok(color_at, 4);
        if (!(color.state == "absent" && !color_at) && !decoded_color && !(color_at && unresolved(color, color_at))) {
            failure = invalid("message.world-source.world_color_state_range_or_count_is_invalid");
            return false;
        }
        const auto &frames = snapshot.packed_normal_transforms;
        if (frames.size() != 3) {
            failure = invalid("message.world-source.world_extra_frame_interface_shape_is_invalid");
            return false;
        }
        for (std::size_t frame = 0; frame < 3; ++frame) {
            const auto &channel = frames[frame];
            std::uint32_t at;
            if (!u32(ugb, layout.layer_frames + frame * sizeof(std::uint32_t), at, failure)) {
                return false;
            }
            if (channel.state == "not_inspected" || (channel.state == "absent" && !at)) {
                continue;
            }
            if (channel.state == "decoded" && at && channel.offset == at && layers >= 1 && layers <= 4 &&
                frame < layers - 1 && source_vertices == count && channel.values && channel.values->size() == count &&
                range_ok(at, 4)) {
                continue;
            }
            if (at && unresolved(channel, at)) {
                continue;
            }
            failure = invalid("message.world-source.world_extra_frame_source_offset_layer_range_or_count_is_invalid");
            return false;
        }
        return true;
    }
    bool validate_world_mesh(
        const WorldSnapshot &snapshot, const asset::MeshData &mesh, diagnostics::Failure &failure) {
        if (!validate_world_channels(snapshot, mesh, failure)) {
            return false;
        }
        const auto &indices = snapshot.native_indices;
        if (indices.state == "decoded_native_packed_v1") {
            return validate_world_indices(snapshot, mesh, failure);
        }
        if (indices.state != "not_inspected" &&
            !(indices.state == "unresolved" && indices.reason && !indices.reason->empty())) {
            failure = invalid("message.world-source.native_index_source_state_is_invalid");
            return false;
        }
        return true;
    }
    bool publish_world_indices(WorldSnapshot &snapshot, const asset::MeshData &mesh, diagnostics::Failure &failure) {
        diagnostics::Failure checked_failure;
        if (validate_world_indices(snapshot, mesh, checked_failure)) {
            snapshot.native_indices.state = "decoded_native_packed_v1";
        } else {
            if (checked_failure.code != "invalid_content") {
                failure = checked_failure;
                return false;
            }
            snapshot.native_indices = {};
            snapshot.native_indices.state = "unresolved";
            snapshot.native_indices.reason = localization::render(checked_failure.message, "en");
        }
        return true;
    }
}

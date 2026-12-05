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
#include <bit>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native {
    bool read_com_map_light_tables(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        ComMapLightTables &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        std::optional<ff::zone::View> body;
        if (!graph.resolve(header, 8, body, failure)) {
            return false;
        }
        if (!body || (body->size != 504 && body->size != 520)) {
            failure = {"unsupported_layout", "FF25 ComMap has no verified authored light body"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(*body, fields, failure)) {
            return false;
        }
        ComMapLightTables tables;
        const auto delta = static_cast<std::uint32_t>(body->size - 504);
        tables.count_slot = 0x5c + delta;
        const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(tables.count_slot, 4));
        if (!count) {
            output = tables;
            return true;
        }
        const auto read_table = [&](std::uint32_t slot, std::size_t stride, ff::ByteSpan &bytes) {
            std::optional<ff::zone::View> rows;
            if (!graph.resolve(*body, slot + delta, rows, failure)) {
                return false;
            }
            if (!rows || rows->size != std::uint64_t(count) * stride) {
                failure = {"invalid_content", "FF25 ComMap authored light table size differs from its declared count"};
                return false;
            }
            return graph.bytes(*rows, bytes, failure);
        };
        if (!read_table(0x60, ComMapLightTables::stride, tables.primary) ||
            !read_table(0xe0, ComMapLightTables::stride, tables.secondary) || !read_table(0xe8, 2, tables.ids)) {
            return false;
        }
        if (body->size == 520) {
            std::optional<std::size_t> null_index;
            for (std::size_t i = 0; i < count; ++i) {
                if (ff::zone::decode<std::uint16_t>(tables.ids.subspan(i * 2, 2)) != 0) {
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
            const auto offset = *null_index * ComMapLightTables::stride;
            const auto primary = tables.primary.subspan(offset, ComMapLightTables::stride);
            const auto secondary = tables.secondary.subspan(offset, ComMapLightTables::stride);
            // 当前 MP 04805219、083d3096 使用 +0xf3 类型及 +0xf0 profile。
            // 两代同长原表均以 ID 0 保存类型 0 和空 profile，两份表必须指向同一布局。
            const auto matches = [&](std::uint32_t profile) {
                const auto is_null = [profile](ff::ByteSpan row) {
                    return row[profile + 3] == 0 && ff::zone::decode<std::uint16_t>(row.subspan(profile, 2)) == 0xffff;
                };
                return is_null(primary) && is_null(secondary);
            };
            const bool legacy = matches(ComMapLightTables::legacy_profile_slot);
            const bool current = matches(ComMapLightTables::current_mp_profile_slot);
            if (legacy == current) {
                failure = {"unsupported_layout", "FF25 ComMap zero light records do not identify one authored light layout"};
                return false;
            }
            if (current) {
                tables.profile_slot = ComMapLightTables::current_mp_profile_slot;
            }
        }
        output = tables;
        return true;
    }

    bool read_world_reflection_probe_routes(const fastfile::PackageGraph &graph,
        fastfile::zone::View probe_table,
        WorldReflectionProbeRoutes &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        constexpr std::uint32_t route_slot = 0x30, count_slot = 0x5c;
        constexpr std::size_t candidate_bytes = 16, pair_bytes = 4;
        ff::ByteSpan fields;
        std::optional<ff::zone::View> candidates;
        if (!graph.bytes(probe_table, fields, failure) ||
            !graph.resolve(probe_table, route_slot, candidates, failure)) {
            return false;
        }
        WorldReflectionProbeRoutes result;
        result.candidate_count = ff::zone::decode<std::uint32_t>(fields.subspan(count_slot, 4));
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
            const auto count = ff::zone::decode<std::uint16_t>(candidate_fields.first(2));
            if (count == 0) {
                ++result.empty_count;
                continue;
            }
            std::optional<ff::zone::View> pair_view;
            if (!graph.resolve(candidate, 8, pair_view, failure)) {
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
                    ff::zone::decode<std::uint16_t>(pairs.subspan(at, 2)),
                    ff::zone::decode<std::uint16_t>(pairs.subspan(at + 2, 2)),
                    at == 0});
            }
        }
        output = std::move(result);
        return true;
    }

    bool read_world_probe_octahedron_addresses(const fastfile::PackageGraph &graph,
        fastfile::zone::View probe_table,
        std::vector<WorldProbeOctahedronAddress> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        constexpr std::uint32_t stride = 52;
        ff::ByteSpan fields;
        std::optional<ff::zone::View> source;
        if (!graph.bytes(probe_table, fields, failure) || !graph.resolve(probe_table, 8, source, failure)) {
            return false;
        }
        const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(0x40, 4));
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
            const auto address = ff::zone::decode<std::uint32_t>(row.subspan(0x30, 4));
            const auto flags = ff::zone::decode<std::uint16_t>(row.subspan(0x2e, 2));
            result.push_back({static_cast<std::uint16_t>(address >> 16),
                static_cast<std::uint16_t>(address),
                (flags & 0x210u) == 0x200u});
        }
        output = std::move(result);
        return true;
    }

    bool read_world_probe_image_table(const fastfile::PackageGraph &graph,
        fastfile::zone::View probe_table,
        WorldProbeOctahedronTable &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        if (probe_table.size != 144) {
            failure = {"unsupported_layout", "FF25 World probe image table has an unexpected header"};
            return false;
        }
        ff::ByteSpan fields;
        WorldProbeOctahedronTable table{};
        if (!graph.bytes(probe_table, fields, failure) || !graph.resolve(probe_table, 0, table.rows, failure)) {
            return false;
        }
        // MP 08628670–08628686 / SP 084a7980–084a7996；原装载器 1e44160 从 +0x54 取总表长。
        table.images_per_state = ff::zone::decode<std::uint32_t>(fields.subspan(0x48, 4));
        table.row_count = ff::zone::decode<std::uint32_t>(fields.subspan(0x54, 4));
        if ((!table.rows && table.row_count != 0) ||
            (table.rows && table.rows->size != std::uint64_t(table.row_count) * 8) ||
            (table.row_count != 0 && table.images_per_state == 0)) {
            failure = {"invalid_content", "FF25 World probe image pointers differ from their declared range"};
            return false;
        }
        output = table;
        return true;
    }

    bool read_world_probe_octahedron_table(const fastfile::PackageGraph &graph,
        fastfile::zone::View partition_table,
        WorldProbeOctahedronTable &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        if (partition_table.size != 40) {
            failure = {"unsupported_layout", "FF25 octahedron table has an unexpected partition probe header"};
            return false;
        }
        ff::ByteSpan fields;
        WorldProbeOctahedronTable table{};
        if (!graph.bytes(partition_table, fields, failure) ||
            !graph.resolve(partition_table, 0x20, table.rows, failure)) {
            return false;
        }
        table.images_per_state = ff::zone::decode<std::uint32_t>(fields.subspan(4, 4));
        table.row_count = ff::zone::decode<std::uint32_t>(fields.subspan(8, 4));
        if ((!table.rows && table.row_count != 0) ||
            (table.rows && table.rows->size != std::uint64_t(table.row_count) * 32) ||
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
        constexpr std::uint32_t stride = 32;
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
        result.format = fields[0x18];
        if (result.format != 0) {
            result.encoded_bytes = ff::zone::decode<std::uint32_t>(fields.subspan(0x10, 4));
            const auto source = ff::zone::decode<std::uint64_t>(fields.subspan(8, 8));
            if ((source >> 63) != 0) {
                if (!graph.resolve(row, 0, result.resident, failure)) {
                    return false;
                }
                if (!result.resident || result.resident->size != result.encoded_bytes ||
                    static_cast<std::uint32_t>(source) != result.encoded_bytes) {
                    failure = {
                        "missing_dependency", "FF25 resident octahedron payload differs from its declared bytes"};
                    return false;
                }
            } else {
                result.stream_key = source;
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

    namespace {
        /** @brief 原 16 B CTSkyLight 描述支持的纹理编码及固定体深度或数组层数。 */
        struct SkyTextureLayout {
            asset::ImageDimension dimension;
            std::uint32_t dxgi, format, extent, flags, block_side, block_bytes;
        };

        /** @brief 读取已核验角色的 CTSkyLight 原流对象，并按描述符冻结每张纹理。 */
        bool read_sky_texture_pair(const fastfile::PackageGraph &graph,
            fastfile::zone::View row,
            fastfile::ByteSpan descriptor,
            std::uint32_t descriptor_offset,
            const std::array<SkyTextureLayout, 2> &layouts,
            const StreamReader &extract,
            std::array<asset::ImageData *, 2> images,
            std::uint64_t &stream_key,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            namespace ff = fastfile;
            // MP 0b2b8cfa–0b2b8dc6 / SP 0b13260a–0b1326d6 将两个 16 B 描述扩展为运行时记录。
            const auto key = ff::zone::decode<std::uint64_t>(descriptor.first<8>());
            const auto flags = ff::zone::decode<std::uint32_t>(descriptor.subspan<0x20, 4>());
            if (!key || (key >> 63) || (flags & 0xc0u) != 0x80u || (flags >> 9) != 2u) {
                failure = {
                    "unsupported_layout", "FF25 CTSkyLight state does not declare the verified texture stream pair"};
                return false;
            }
            std::optional<ff::zone::View> table;
            if (!graph.resolve(row, descriptor_offset + 8, table, failure)) {
                return false;
            }
            if (!table || table->size != 32) {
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
                const auto &layout = layouts[slot];
                const auto desc = source.subspan(slot * 16, 16);
                const auto length = ff::zone::decode<std::uint32_t>(desc.first<4>());
                const auto width = ff::zone::decode<std::uint16_t>(desc.subspan<4, 2>());
                const auto height = ff::zone::decode<std::uint16_t>(desc.subspan<6, 2>());
                const auto extent = ff::zone::decode<std::uint16_t>(desc.subspan<8, 2>());
                const auto offset = ff::zone::decode<std::uint32_t>(desc.last<4>());
                // MP 0b2be24e–0b2be305 / SP 0b137b8e–0b137c45 将低位 extent 解释为体深度或数组层数。
                const bool volume = layout.dimension == asset::ImageDimension::d3;
                const std::size_t block_rows = (std::size_t(height) + layout.block_side - 1) / layout.block_side;
                const std::size_t block_columns = (std::size_t(width) + layout.block_side - 1) / layout.block_side;
                const std::size_t encoded = block_rows * block_columns * extent * layout.block_bytes;
                if (!width || !height || extent != layout.extent || desc[10] != layout.flags ||
                    desc[11] != layout.format || !length || length != encoded || offset != stream_bytes ||
                    encoded > ff::zone::max_allocation - stream_bytes) {
                    failure = {"unsupported_image_format",
                        "FF25 CTSkyLight state texture differs from its verified stream layout"};
                    return false;
                }
                auto &image = *images[slot];
                image.internal_format = desc[11];
                image.dxgi_format = layout.dxgi;
                image.width = width;
                image.height = height;
                image.depth = volume ? extent : 1;
                image.array_layers = volume ? 1 : extent;
                image.dimension = layout.dimension;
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
        ff::ByteSpan row_bytes;
        if (!graph.bytes(row, row_bytes, failure)) {
            return false;
        }
        if (row_bytes.size() != 144) {
            failure = {"invalid_content", "FF25 sky SVD variant row is not 144 bytes"};
            return false;
        }
        constexpr std::array<SkyTextureLayout, 2> layouts{{
            {asset::ImageDimension::d3, 96, 0x33, 8, 1, 4, 16},
            {asset::ImageDimension::d2_array, 10, 0x14, 6, 0x81, 1, 8},
        }};
        asset::SceneSkySvdVariant variant;
        if (!read_sky_texture_pair(graph,
                row,
                row_bytes.subspan<0x60, 40>(),
                0x60,
                layouts,
                extract,
                {&variant.coefficients.image, &variant.basis.image},
                variant.stream_key,
                failure,
                stop)) {
            return false;
        }
        variant.mask = ff::zone::decode<std::uint64_t>(row_bytes.subspan<0x88, 8>());
        variant.coefficients.source = world;
        variant.basis.source = world;
        output = std::move(variant);
        return true;
    }

    std::optional<std::uint32_t> world_environment_frame_slot(std::size_t world_size) {
        switch (world_size) {
        case 0xb370: {
            return 0x5ab0;
        }
        case 0xbeb0:
        case 0xc528: {
            return 0x5cb0;
        }
        case 0xc530:
        case 0xc538: {
            return 0x5cb8;
        }
        default: {
            return std::nullopt;
        }
        }
    }

    bool read_world_fallback_probe_regions(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        std::optional<WorldFallbackProbeRegions> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        if (world.size != 0xc528 && world.size != 0xc530 && world.size != 0xc538 && world.size != 0xbeb0) {
            output.reset();
            return true;
        }
        // MP 0899dd2a–0899de51 / SP 0880f4aa–0880f5d1 按源行序复制 24 B 到运行时视区。
        const std::uint32_t count_slot = world.size == 0xc528 || world.size == 0xbeb0 ? 0x5d48 : 0x5d50;
        const auto table_slot = count_slot + 8;
        ff::ByteSpan fields;
        std::optional<ff::zone::View> table;
        if (!graph.bytes(world, fields, failure) || !graph.resolve(world, table_slot, table, failure)) {
            return false;
        }
        const auto count = ff::zone::decode<std::int32_t>(fields.subspan(count_slot, 4));
        if (count < 0 || std::uint32_t(count) > WorldFallbackProbeRegions::root_capacity ||
            (table && table->size != std::uint64_t(count) * WorldFallbackProbeRegions::stride)) {
            failure = {"invalid_content", "FF25 World fallback probe view region table differs from its declared rows"};
            return false;
        }
        if (count && !table) {
            failure = {"missing_dependency", "FF25 World fallback probe view region table is unbound"};
            return false;
        }
        // MP 0899df40–0899df4c / SP 0880f6c0–0880f6cc 仅在分层装配路径应用目标索引。
        const auto layered_destination = ff::zone::decode<std::int32_t>(fields.subspan(table_slot + 8, 4));
        // MP 0899dced / SP 0880f46d 从 World 发布视区查找未命中的原回退标志。
        const bool first_on_miss = fields[count_slot + 0x14] != 0;
        // 40 B 根记录在原 World 分区槽之前，MP 从 +0x7784 开始，SP 额外材质槽后移八字节。
        const auto root_slot = world.size == 0xc528 ? 0x777cu : world.size == 0xc538 ? 0x778cu : 0x7784u;
        WorldFallbackProbeRegions source{table_slot,
            layered_destination,
            first_on_miss,
            {},
            fields.subspan(root_slot, std::uint32_t(count) * WorldFallbackProbeRegions::root_stride)};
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
        if (frame.size != 0x238 && frame.size != 0x230) {
            failure = {"unsupported_layout", "FF25 fallback probe source has an unexpected environment frame layout"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(frame, fields, failure)) {
            return false;
        }
        const bool extended = frame.size == 0x238;
        const auto shift = extended ? 0u : 8u;
        // MP 086e055f–086e0ada / SP 08559da9–0855a327 在原行之间选择并复制半精度探针。
        asset::SceneFallbackProbes probes;
        probes.inline_probe = iw_fastfile::fallback_probe_words(fields.subspan(0x17c - shift).first<58>());
        if (extended) {
            // MP 087f6a7d / SP 0866979d 核对当前光照状态的 World 上限。
            const auto limit = ff::zone::decode<std::int32_t>(fields.subspan(0x224, 4));
            if (limit < 0) {
                failure = {"invalid_content", "FF25 World lighting state limit is negative"};
                return false;
            }
            probes.lighting_state_limit = static_cast<std::uint32_t>(limit);
        }
        const auto table =
            [&](std::size_t count_slot, std::size_t stride, ff::ByteSpan &rows, std::optional<ff::zone::View> &source) {
            const auto count = ff::zone::decode<std::int32_t>(fields.subspan(count_slot, 4));
            if (count < 0) {
                failure = {"invalid_content", "FF25 fallback probe table has a negative count"};
                return false;
            }
            if (count == 0) {
                return true;
            }
            if (!graph.resolve(frame, count_slot + 8, source, failure)) {
                return false;
            }
            if (!source) {
                failure = {"missing_dependency", "FF25 fallback probe table is unbound"};
                return false;
            }
            if (source->size != std::size_t(count) * stride) {
                failure = {"invalid_content", "FF25 fallback probe source extent differs from its declared rows"};
                return false;
            }
            return graph.bytes(*source, rows, failure);
        };
        constexpr std::size_t variant_stride = 64;
        const std::size_t state_stride = extended ? 128 : 120;
        ff::ByteSpan variants, states;
        std::optional<ff::zone::View> variant_source, state_source;
        if (!table(0x210 - shift, variant_stride, variants, variant_source) ||
            !table(0x228 - shift, state_stride, states, state_source)) {
            return false;
        }
        for (std::size_t index = 0; index < variants.size(); index += variant_stride) {
            probes.variants.push_back(iw_fastfile::fallback_probe_words(variants.subspan(index).first<58>()));
        }
        for (std::size_t index = 0; index < states.size(); index += state_stride) {
            const auto row = states.subspan(index, state_stride);
            asset::SceneFallbackProbeState probe;
            probe.coefficients = iw_fastfile::fallback_probe_words(row.first<58>());
            if (extended) {
                // MP 087beed0 / SP 0862fc20 匹配掩码，MP 086e093d / SP 0855a18d 调用 ldexp。
                probe.selection_mask = ff::zone::decode<std::uint64_t>(row.subspan(0x70, 8));
                probe.scale_exponent = ff::zone::decode<std::int32_t>(row.subspan(0x40, 4));
                probe.sky_texture_gate = row[0x78] == 1;
                if (*probe.sky_texture_gate) {
                    // MP 087c684d / SP 0863773d 以 +0x78 启用行 +0x48 中的独立回退纹理。
                    constexpr std::uint32_t descriptor_offset = 0x48;
                    constexpr std::array<SkyTextureLayout, 2> layouts{{
                        {asset::ImageDimension::d2, 26, 0x28, 1, 1, 1, 4},
                        {asset::ImageDimension::d2_array, 31, 0x36, 6, 0x81, 1, 4},
                    }};
                    ff::zone::View state_view;
                    if (!graph.subview(*state_source, index, state_stride, state_view, failure)) {
                        return false;
                    }
                    asset::SceneSkyFallbackTextures textures;
                    textures.source = world;
                    diagnostics::Failure texture_failure;
                    if (read_sky_texture_pair(graph,
                            state_view,
                            row.subspan<descriptor_offset, 40>(),
                            descriptor_offset,
                            layouts,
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
            constexpr auto stride = WorldFallbackProbeRegions::stride;
            view_regions.rows.resize(regions->rows.size() / stride);
            for (std::size_t index = 0; index < view_regions.rows.size(); ++index) {
                const auto coarse = regions->root_bounds.subspan(index * WorldFallbackProbeRegions::root_stride);
                const auto row = regions->rows.subspan(index * stride, stride);
                asset::SceneFallbackProbeRegion region;
                bool published = true;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const auto at = axis * 4;
                    const auto minimum = ff::zone::decode<float>(coarse.subspan(at, 4));
                    const auto maximum = ff::zone::decode<float>(coarse.subspan(at + 12, 4));
                    region.center[axis] = ff::zone::decode<float>(row.subspan(at, 4));
                    region.half_extent[axis] = ff::zone::decode<float>(row.subspan(at + 12, 4));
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

    bool world_weather_rows(const fastfile::PackageGraph &graph,
        fastfile::zone::View world,
        std::optional<fastfile::zone::View> &rows,
        std::uint32_t &count,
        diagnostics::Failure &failure) {
        if (world.size != 0xc528 && world.size != 0xc530 && world.size != 0xc538 &&
            world.size != 0xb370 && world.size != 0xbeb0) {
            return true;
        }
        // MP 01cf64b0 使用 240 B，已有的 World 路径继续使用 224 B。
        const auto stride = world.size == 0xbeb0 ? 240 : 224;
        const auto offset = world.size - 0x2e0;
        fastfile::ByteSpan fields;
        if (!graph.bytes(world, fields, failure)) {
            return false;
        }
        count = fastfile::zone::decode<std::uint32_t>(fields.subspan(offset + 8, 4));
        if (count == 0) {
            return true;
        }
        if (!graph.resolve(world, offset + 16, rows, failure)) {
            return false;
        }
        if (!rows || rows->size != std::uint64_t(count) * stride) {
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
        if (world.size != 0xb370 && world.size != 0xc528 && world.size != 0xc530 &&
            world.size != 0xc538 && world.size != 0xbeb0) {
            failure = {"unsupported_layout", "FF25 World sparse weather has an unverified root"};
            return false;
        }
        // SP 01ddd39a / 01de3d33 将 +0xc280 交给原加载器，087fa62b..087fa73c 消费此表。
        const auto descriptor = static_cast<std::uint32_t>(world.size - 0x2b8);
        fastfile::ByteSpan fields;
        if (!graph.bytes(world, fields, failure)) {
            return false;
        }
        WorldWeatherSparseTable result{descriptor,
            decode<std::uint16_t>(fields.subspan(descriptor, 2)),
            decode<std::uint16_t>(fields.subspan(descriptor + 4, 2)),
            fields[descriptor + 16]};
        if (!graph.resolve(world, descriptor + 8, result.tiles, failure)) {
            return false;
        }
        if ((result.tiles && result.tiles->size != result.tile_extent * result.count) ||
            (!result.tiles && result.count)) {
            failure = {"missing_dependency", "FF25 World sparse weather tile table differs from its declaration"};
            return false;
        }
        output = result;
        return true;
    }

    bool read_sparse_weather_variants(const fastfile::PackageGraph &graph,
        fastfile::zone::View owner,
        std::size_t offset,
        std::uint16_t count,
        std::optional<fastfile::zone::View> &output,
        diagnostics::Failure &failure) {
        std::optional<fastfile::zone::View> variants;
        if (!graph.resolve(owner, offset, variants, failure)) {
            return false;
        }
        if ((variants && variants->size != WorldWeatherSparseTable::variant_extent * count) || (!variants && count)) {
            failure = {"missing_dependency", "FF25 sparse weather variants differ from their declaration"};
            return false;
        }
        output = variants;
        return true;
    }

    namespace {
        /// @brief 读取 40 B 页描述符，保留 16 B 纹理行的原序，并核验驻留载荷范围。
        bool read_vtm_page(const fastfile::PackageGraph &graph,
            fastfile::zone::View descriptor,
            WorldVirtualTexturePage &output,
            diagnostics::Failure &failure) {
            namespace ff = fastfile;
            constexpr std::size_t layer_stride = 16;
            ff::ByteSpan bytes;
            if (!graph.bytes(descriptor, bytes, failure)) {
                return false;
            }
            if (bytes.size() != 40) {
                failure = {"unsupported_layout", "FF25 vtmdata page descriptor differs from the verified layout"};
                return false;
            }
            const auto flags = ff::zone::decode<std::uint32_t>(bytes.subspan(32, 4));
            if ((flags & 0xc0u) != 0x80u) {
                failure = {"unsupported_layout", "FF25 vtmdata page does not use the verified texture descriptor mode"};
                return false;
            }
            WorldVirtualTexturePage page;
            std::optional<ff::zone::View> texture_rows;
            if (!graph.resolve(descriptor, 8, texture_rows, failure) ||
                !graph.resolve(descriptor, 16, page.resident, failure)) {
                return false;
            }
            const auto table_bytes = (flags >> 5) & 0xfffffff0u;
            if (!texture_rows || texture_rows->size != table_bytes || !table_bytes) {
                failure = {"invalid_content", "FF25 vtmdata texture descriptor table differs from its declaration"};
                return false;
            }
            const auto stream_state = ff::zone::decode<std::int32_t>(bytes.subspan(4, 4));
            if (stream_state < 0) {
                const auto declared_bytes = ff::zone::decode<std::uint32_t>(bytes.first(4));
                if (!page.resident || page.resident->size != declared_bytes) {
                    failure = {"invalid_content", "FF25 vtmdata resident page differs from its declaration"};
                    return false;
                }
            } else {
                page.stream_key = ff::zone::decode<std::uint64_t>(bytes.first(8));
                if (!page.stream_key || page.resident) {
                    failure = {"invalid_content", "FF25 vtmdata streamed page lacks a distinct source key"};
                    return false;
                }
            }
            ff::ByteSpan layers;
            if (!graph.bytes(*texture_rows, layers, failure)) {
                return false;
            }
            page.layers.resize(layers.size() / layer_stride);
            for (std::size_t index = 0; index < page.layers.size(); ++index) {
                const auto row = layers.subspan(index * layer_stride, layer_stride);
                const auto storage = ff::zone::decode<std::uint32_t>(row.first(4));
                const auto offset = ff::zone::decode<std::uint32_t>(row.subspan(12, 4));
                if (!storage || offset == UINT32_MAX) {
                    continue;
                }
                // MP 07D8AA23 / SP 07EEA603 保留尺寸、mip 数及原格式。SP 0B043A98 / 0B043C2D 将偏移加到载荷起点。
                const auto format = image_dxgi_format(row[11]);
                if (ff::zone::decode<std::uint16_t>(row.subspan(8, 2)) != 1 || (row[10] & 0x7fu) != 1 || !format) {
                    failure = {"unsupported_layout", "FF25 vtmdata texture is outside the verified 2D mip layout"};
                    return false;
                }
                const auto width = ff::zone::decode<std::uint16_t>(row.subspan(4, 2));
                const auto height = ff::zone::decode<std::uint16_t>(row.subspan(6, 2));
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
                    WorldVirtualTextureLayer{width, height, format, offset, storage, encoded, row[11]};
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
        constexpr std::size_t set_stride = 32, pair_stride = 16;
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        if (root.size() != 72) {
            failure = {"unsupported_layout", "FF25 vtmdata root differs from the verified 72-byte layout"};
            return false;
        }
        const auto set_count = ff::zone::decode<std::uint32_t>(root.subspan(0x3c, 4));
        std::optional<ff::zone::View> sets;
        if (!graph.resolve(header, 0x40, sets, failure)) {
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
                !graph.bytes(set, fields, failure) || !graph.resolve(set, 0x18, pairs, failure)) {
                return false;
            }
            const auto pair_count = ff::zone::decode<std::uint32_t>(fields.subspan(0x10, 4));
            if ((!pairs && pair_count) || (pairs && pairs->size != pair_stride * std::uint64_t{pair_count})) {
                failure = {"invalid_content", "FF25 vtmdata descriptor pairs differ from their declaration"};
                return false;
            }
            result.push_back({pair_count, pairs, {fields[0], fields[1]}});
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
        constexpr std::size_t pair_stride = 16;
        if (!set.pairs || index >= set.pair_count) {
            failure = {"invalid_content", "FF25 vtmdata page pair lies outside the original table"};
            return false;
        }
        ff::zone::View pair;
        ff::ByteSpan tokens;
        if (!graph.subview(*set.pairs, pair_stride * index, pair_stride, pair, failure) ||
            !graph.bytes(pair, tokens, failure)) {
            return false;
        }
        std::array<WorldVirtualTexturePage, 2> pages;
        for (std::size_t slot = 0; slot < pages.size(); ++slot) {
            const auto offset = slot * 8;
            std::optional<ff::zone::View> descriptor;
            if (!graph.resolve(pair, offset, descriptor, failure)) {
                return false;
            }
            if (descriptor && !read_vtm_page(graph, *descriptor, pages[slot], failure)) {
                return false;
            }
            if (!descriptor && ff::zone::decode<std::uint64_t>(tokens.subspan(offset, 8))) {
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
            // MP 0855E26F…0855E2D5 / SP 087B0ADF…087B0B45 由中心和半宽计算来源坐标范围。
            for (std::size_t axis = 0; axis < 2; ++axis) {
                const auto center = ff::zone::decode<float>(root.subspan(8 + 4 * axis, 4));
                const auto half = ff::zone::decode<float>(root.subspan(0x14 + 4 * axis, 4));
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

        /// @brief 解出缓冲内紧随 0xc0 字节包头的两个实例组。两组均按 4 字节对齐，以 28 字节步进。
        bool decode_terrain_decal_region(fastfile::ByteSpan payload,
            std::size_t definition_count,
            asset::SceneTerrainDecalRegion &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            namespace wire = fastfile::zone;
            constexpr std::size_t header_bytes = 0xc0, placement_bytes = 28;
            if (payload.size() < header_bytes) {
                failure = {"invalid_content", "FF25 terrain decal region header is truncated"};
                return false;
            }
            // MP 022A17D0 / SP 023888C0 跳过头部缓存指针，以每组的三个计数定位压缩实例。
            // MP 08379DE0 / SP 085BCD30 按同一组索引访问原实例。
            std::size_t cursor = header_bytes;
            for (std::size_t index = 0; index < output.groups.size(); ++index) {
                auto &group = output.groups[index];
                std::uint64_t count = 0;
                for (std::size_t range = 0; range < group.range_counts.size(); ++range) {
                    group.range_counts[range] =
                        wire::decode<std::uint32_t>(payload.subspan(0xa8 + (index * 3 + range) * 4, 4));
                    count += group.range_counts[range];
                }
                const auto present = wire::decode<std::uint64_t>(payload.subspan(8 + index * 8, 8));
                if ((!present && count) || count > (payload.size() - cursor) / placement_bytes) {
                    failure = {"invalid_content", "FF25 terrain decal instance ranges exceed the region payload"};
                    return false;
                }
                group.placements.reserve(static_cast<std::size_t>(count));
                for (std::size_t i = 0; i < count; ++i, cursor += placement_bytes) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto row = payload.subspan(cursor, placement_bytes);
                    const auto selector = wire::decode<std::uint16_t>(row.subspan(0x10, 2));
                    asset::SceneTerrainDecalPlacement placement;
                    placement.center = {wire::decode<float>(row.first(4)), wire::decode<float>(row.subspan(4, 4))};
                    placement.definition = selector & 0x7ffu;
                    if (placement.definition >= definition_count ||
                        !std::isfinite(placement.center[0]) || !std::isfinite(placement.center[1])) {
                        failure = {"invalid_content", "FF25 terrain decal instance has an invalid position or definition"};
                        return false;
                    }
                    if (index == 0) {
                        placement.half_axis_u = {terrain_decal_axis(wire::decode<std::uint16_t>(row.subspan(8, 2))),
                            terrain_decal_axis(wire::decode<std::uint16_t>(row.subspan(10, 2)))};
                        placement.half_axis_v = {terrain_decal_axis(wire::decode<std::uint16_t>(row.subspan(12, 2))),
                            terrain_decal_axis(wire::decode<std::uint16_t>(row.subspan(14, 2)))};
                    } else {
                        const auto page = wire::decode<std::uint32_t>(row.subspan(0xc, 4));
                        placement.page =
                            asset::SceneTerrainDecalPage{page & 0x7ffffu, static_cast<std::uint16_t>(page >> 19u)};
                    }
                    // 原绘制行 +0x68 的翻转位由作者实例选择器的高位提供。
                    placement.blend_selector = static_cast<std::uint8_t>((selector >> 11u) & 3u);
                    placement.flip_u = (selector & 0x4000u) != 0;
                    placement.flip_v = (selector & 0x8000u) != 0;
                    constexpr float unorm8 = 1.f / 255.f;
                    placement.saturation = unorm8 * row[0x16];
                    for (std::size_t channel = 0; channel < placement.tint.size(); ++channel) {
                        placement.tint[channel] = unorm8 * row[0x18 + channel];
                    }
                    group.placements.push_back(placement);
                }
            }
            return true;
        }
    }

    bool read_world_terrain_decal_regions(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        std::size_t definition_count,
        std::vector<asset::SceneTerrainDecalRegion> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        constexpr std::size_t region_bytes = 48;
        ff::ByteSpan root;
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        if (root.size() != 1008 && root.size() != 1016) {
            failure = {"unsupported_layout", "FF25 terrain root differs from the verified decal region layout"};
            return false;
        }
        const std::size_t extra = root.size() - 1008;
        const auto count = ff::zone::decode<std::uint16_t>(root.subspan(0x20c + extra, 2));
        std::optional<ff::zone::View> regions;
        if (!graph.resolve(header, 0x1f0 + extra, regions, failure)) {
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
                !graph.bytes(region, descriptor, failure) || !graph.resolve(region, 0, data, failure)) {
                return false;
            }
            if (!data) {
                if (ff::zone::decode<std::uint64_t>(descriptor.first(8))) {
                    prepared[i].diagnostic =
                        asset::DataDiagnostic{"missing_dependency", "FF25 terrain decal region payload is unavailable"};
                }
                continue;
            }
            ff::ByteSpan payload;
            if (!graph.bytes(*data, payload, failure)) {
                return false;
            }
            if (payload.size() != ff::zone::decode<std::uint32_t>(descriptor.subspan(8, 4))) {
                prepared[i].diagnostic =
                    asset::DataDiagnostic{"invalid_content", "FF25 terrain decal region payload length differs from its declaration"};
                continue;
            }
            asset::SceneTerrainDecalRegion decoded;
            diagnostics::Failure reason;
            if (!decode_terrain_decal_region(payload, definition_count, decoded, reason, stop)) {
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
        if (root.size() != 1008 && root.size() != 1016) {
            failure = {"unsupported_layout", "FF25 terrain root differs from the verified high LOD layouts"};
            return false;
        }
        // SP 085A55A8 / MP 08363A78 用声明的总索引数创建 16 位索引缓冲。
        // SP 085A4E70/80 / MP 08363340/50 向实际绘制发布网格数和每网格顶点数。
        const std::size_t extra = root.size() - 1008;
        const auto count = ff::zone::decode<std::uint32_t>(root.subspan(0x6c + extra, 4));
        std::optional<ff::zone::View> view;
        if (!graph.resolve(header, 0x78 + extra, view, failure)) {
            return false;
        }
        if ((view ? view->size : 0) != std::uint64_t{count} * sizeof(std::uint16_t)) {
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
        prepared.patch_count = ff::zone::decode<std::uint32_t>(root.subspan(0x70 + extra, 4));
        prepared.vertices_per_patch = ff::zone::decode<std::uint32_t>(root.subspan(0x74 + extra, 4));
        prepared.indices.reserve(count);
        for (std::size_t offset = 0; offset < bytes.size(); offset += sizeof(std::uint16_t)) {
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
        if (root.size() != 1008 && root.size() != 1016) {
            failure = {"unsupported_layout", "FF25 terrain root differs from the verified AVT layouts"};
            return false;
        }
        // MP 021B1280 / SP 022B7AF0 仅发布原 +8 等于 1 的地形源。
        WorldTerrainTextureBindings result;
        result.enabled = root[8] == 1;
        if (!result.enabled) {
            output = std::move(result);
            return true;
        }
        const std::size_t extra = root.size() - 1008;
        const auto count = [&](std::size_t offset) {
            return ff::zone::decode<std::uint32_t>(root.subspan(extra + offset, 4));
        };
        constexpr std::size_t layer_bytes = 584, decal_bytes = 72;
        // 两侧 GPU 生产器仅使用序列表的运行时层数前缀。
        const auto layer_count = count(0xf4), layer_table_count = count(0x128);
        const auto decal_count = count(0x12c), image_count = count(0x2f8);
        const auto projected_decal_count = count(0x208);
        if (layer_count > layer_table_count) {
            failure = {"invalid_content", "FF25 AVT layer count exceeds the authored terrain layer table"};
            return false;
        }
        const auto table = [&](std::size_t offset,
                              std::size_t rows,
                              std::size_t stride,
                              std::optional<ff::zone::View> &view) {
            if (!graph.resolve(header, extra + offset, view, failure)) {
                return false;
            }
            if ((view ? view->size : 0) != rows * stride) {
                failure = {"invalid_content", "FF25 AVT terrain table extent does not match the authored count"};
                return false;
            }
            return true;
        };
        std::optional<ff::zone::View> layer_table, decal_table, projected_decal_table;
        const std::size_t projected_decal_bytes = 44 + extra;
        if (!table(0x138, layer_table_count, layer_bytes, layer_table) ||
            !table(0x140, decal_count, decal_bytes, decal_table) ||
            !table(0x200, projected_decal_count, projected_decal_bytes, projected_decal_table) ||
            !table(0x300, image_count, 8, result.image_table)) {
            return false;
        }

        ff::ByteSpan images;
        if (result.image_table && !graph.bytes(*result.image_table, images, failure)) {
            return false;
        }
        result.referenced_images.resize(image_count);
        const auto bind_row = [&](ff::ByteSpan indices, const auto &slots, auto &row) {
            for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                const auto index = ff::zone::decode<std::uint16_t>(indices.subspan(slots[slot] * 2, 2));
                if (index == 0xffff || index >= image_count) {
                    continue;
                }
                if (ff::zone::decode<std::uint64_t>(images.subspan(std::size_t{index} * 8, 8))) {
                    result.referenced_images[index] = true;
                    row[slot] = index;
                }
            }
        };
        // MP 08364A90 / SP 085A6510: 原 20 B 索引重排至 TerrainLayerData 的 0x64..0x84。
        constexpr std::array<std::size_t, 9> layer_slots{0, 1, 3, 2, 6, 7, 8, 9, 4};
        result.layers.resize(layer_count);
        for (std::size_t i = 0; i < result.layers.size(); ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ff::zone::View layer;
            std::optional<ff::zone::View> indices;
            if (!graph.subview(*layer_table, i * layer_bytes, layer_bytes, layer, failure) ||
                !graph.resolve(layer, 8, indices, failure)) {
                return false;
            }
            if (!indices || indices->size != 20) {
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
        constexpr std::array<std::size_t, 6> decal_slots{0, 3, 1, 2, 4, 5};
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
            bind_row(decals.subspan(i * decal_bytes + 8, 12), decal_slots, result.procedural_decals[i]);
        }

        // MP 07D87470 / SP 07EE7080 将图像引用写入绘制行的 0x30、0x34、0x38、0x40、0x44、0x48。
        // 0x3c 始终使用渲染器内部的固定图像。MP 参数行的图像索引比 SP 后移 8 B。
        constexpr std::array<std::size_t, 6> projected_decal_slots{0, 2, 1, 3, 5, 6};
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
            const auto indices = projected_decals.subspan(i * projected_decal_bytes + 0x1c + extra, 14);
            bind_row(indices, projected_decal_slots, result.projected_decals[i]);
        }
        output = std::move(result);
        return true;
    }

    WorldWeatherDepthLayout world_weather_depth_layout(std::size_t world_size) {
        if (world_size == 0xb370) {
            return {0x5b5c, 0x5b68, {}};
        }
        if (world_size == 0xc528) {
            return {0x6d20, 0x6d28, 0x6d30};
        }
        return {0x6d28, 0x6d30, 0x6d38};
    }

    WorldWeatherDepthSource world_weather_depth_source(fastfile::ByteSpan world, std::uint32_t selector) {
        return {world[selector],
            fastfile::zone::decode<float>(world.subspan(selector + 4, 4)),
            fastfile::zone::decode<float>(world.subspan(selector + 8, 4))};
    }

    bool read_world_weather_depth_tile_slots(const fastfile::PackageGraph &graph,
        fastfile::zone::View collision,
        std::vector<WorldWeatherDepthTileSlot> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        constexpr std::uint32_t grid_size = 32 * 32, group_bytes = 16;
        std::optional<ff::zone::View> table;
        if (!graph.resolve(collision, 88, table, failure)) {
            return false;
        }
        std::vector<WorldWeatherDepthTileSlot> slots;
        if (!table) {
            output.clear();
            return true;
        }
        if (table->size != grid_size * group_bytes) {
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
            const auto offset = index * group_bytes;
            const auto count = ff::zone::decode<std::uint32_t>(fields.subspan(offset, 4));
            if (!count) {
                continue;
            }
            std::optional<ff::zone::View> candidates;
            if (!graph.resolve(*table, offset + 8, candidates, failure)) {
                return false;
            }
            if (!candidates || candidates->size != std::uint64_t(count) * 16) {
                failure = {"dependency_unresolved", "FF25 ColMap weather depth candidates do not match their count"};
                return false;
            }
            constexpr float origin = -131072.f;
            slots.push_back({index,
                count,
                *candidates,
                {origin + world_weather_depth_tile_extent * static_cast<float>(index % 32u),
                    origin + world_weather_depth_tile_extent * static_cast<float>(index / 32u)}});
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
        if (fields.size() != 160) {
            failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion tile header"};
            return false;
        }
        const auto word = [&](std::size_t at) { return ff::zone::decode<std::uint32_t>(fields.subspan(at, 4)); };
        const auto height = [&](std::size_t at) { return ff::zone::decode<float>(fields.subspan(at, 4)); };
        const auto min_z = height(8), max_z = height(12);
        const auto node_count = word(0x4c);
        const auto last_level = fields[0x52];
        if (!std::isfinite(min_z) || !std::isfinite(max_z) || min_z > max_z || !std::isfinite(max_z - min_z) ||
            last_level > 12 || node_count < 4 || node_count % 4 || word(0x18) != 0) {
            failure = {"invalid_content", "FF25 indoor exclusion tile tree bounds or root is invalid"};
            return false;
        }
        const auto damage_count = word(0x54);
        const auto node_bytes = std::size_t(node_count) * sizeof(std::uint32_t);
        ff::ByteSpan packed, damage_records;
        StreamData stream;
        if (word(0x64) == 0xffffffffu && word(0x60) == node_bytes) {
            if (damage_count) {
                failure = {"unsupported_layout", "Unsupported FF25 resident indoor exclusion damage buffer"};
                return false;
            }
            std::optional<ff::zone::View> nodes;
            if (!graph.resolve(tile, 0x70, nodes, failure)) {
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
            if (!graph.resolve(tile, 0x68, descriptors, failure)) {
                return false;
            }
            ff::ByteSpan metadata;
            if (descriptors && !graph.bytes(*descriptors, metadata, failure)) {
                return false;
            }
            const auto key = ff::zone::decode<std::uint64_t>(fields.subspan(0x60, 8));
            if (!key || (word(0x64) & 0x80000000u) || (word(0x80) & 0xc0u) || metadata.size() != 32 ||
                ff::zone::decode<std::uint32_t>(metadata.subspan(4, 4)) != 0 ||
                ff::zone::decode<std::uint32_t>(metadata.subspan(8, 4)) != 4 ||
                ff::zone::decode<std::uint32_t>(metadata.subspan(12, 4)) != node_count ||
                ff::zone::decode<std::uint32_t>(metadata.subspan(28, 4)) != damage_count) {
                failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion node stream variant"};
                return false;
            }
            std::size_t stream_bytes = node_bytes;
            constexpr std::size_t damage_stride = 12;
            if (damage_count) {
                if (ff::zone::decode<std::uint32_t>(metadata.subspan(20, 4)) != node_bytes ||
                    ff::zone::decode<std::uint32_t>(metadata.subspan(24, 4)) != damage_stride) {
                    failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion damage stream variant"};
                    return false;
                }
                // 原变体将节点和破坏记录放入同一流，完整上传按 16 字节对齐。
                const auto data_bytes = node_bytes + std::size_t(damage_count) * damage_stride;
                stream_bytes = (data_bytes + 15u) & ~std::size_t{15};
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
            damage_records = bytes.subspan(node_bytes, std::size_t(damage_count) * damage_stride);
        }

        std::vector<asset::SceneWeatherDepthNode> nodes(node_count);
        const auto height_scale = (max_z - min_z) * 0x1p-29f;
        const auto level_offset = [&](std::uint32_t level) { return word(0x18u + level * 4u); };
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
                const auto value = ff::zone::decode<std::uint32_t>(packed.subspan(std::size_t(node_index) * 4, 4));
                const auto tag = value & 7u, bits = value >> 3u;
                if (tag == 1) {
                    nodes[node_index].height = static_cast<float>(bits) * height_scale + min_z;
                } else if (tag == 2 && level < last_level) {
                    const auto child = std::uint64_t(end) + std::uint64_t(bits) * 4u;
                    if (child + 4 > next_end) {
                        failure = {"invalid_content", "FF25 indoor exclusion child group is outside the next level"};
                        return false;
                    }
                    nodes[node_index].first_child = static_cast<std::uint32_t>(child);
                } else if (tag == 4 && !damage_records.empty() && bits < damage_count) {
                    // 原 t1 记录的首高度用于状态位为 0 的完整瓦片，普通预览保持此初始状态。
                    const auto intact = ff::zone::decode<std::uint32_t>(
                        damage_records.subspan(std::size_t(bits) * 12u, 4));
                    nodes[node_index].height = static_cast<float>(intact) * height_scale + min_z;
                } else if (tag != 0 && tag != 2) {
                    failure = {"unsupported_layout", "Unsupported FF25 indoor exclusion node tag"};
                    return false;
                }
            }
        }
        output = std::move(nodes);
        return true;
    }

    WorldWeatherVolumeDescriptor world_weather_volume_descriptor(fastfile::ByteSpan bytes) {
        // MP 08a2b357–08a2b3e7、SP 0889c266–0889c2f3；图像选择见 MP 08a36220、SP 088a20d0。
        const auto amount = [&](std::size_t offset) {
            return fastfile::zone::decode<float>(bytes.subspan(offset, 4));
        };
        const auto word = [&](std::size_t offset) {
            return fastfile::zone::decode<std::uint32_t>(bytes.subspan(offset, 4));
        };
        return {{amount(4), amount(12), amount(16)},
            amount(20),
            amount(24),
            amount(0x1c),
            word(0),
            word(0x28),
            {word(0x2c), word(0x30)},
            word(0x34),
            {amount(0x38), amount(0x3c)},
            {amount(0x40), amount(0x44)},
            {amount(0x48), amount(0x4c)},
            {amount(0x50), amount(0x54), amount(0x58)},
            {amount(0x60), amount(0x64)},
            {amount(0x68), amount(0x6c)},
            {amount(0x70), amount(0x74)},
            {amount(0x78), amount(0x7c), amount(0x80), amount(0x84)}};
    }

    asset::SceneWeatherVolumeBounds world_weather_volume_bounds(fastfile::ByteSpan bytes) {
        // MP 08a2b0a3–08a2b169、SP 0889bfb0–0889c081。
        const auto vector = [&](std::size_t offset) {
            return asset::Vec3{fastfile::zone::decode<float>(bytes.subspan(offset, 4)),
                fastfile::zone::decode<float>(bytes.subspan(offset + 4, 4)),
                fastfile::zone::decode<float>(bytes.subspan(offset + 8, 4))};
        };
        return {vector(0), {vector(12), vector(24), vector(36)}, vector(48)};
    }

    bool read_world_weather_projection_table(const fastfile::PackageGraph &graph,
        fastfile::zone::View rows,
        std::size_t row_offset,
        fastfile::ByteSpan row_bytes,
        WorldWeatherProjectionGroup group,
        WorldWeatherProjectionTable &output,
        diagnostics::Failure &failure) {
        // MP 08a36271/08a3628c，SP 088a2121/088a213c。原加载器的 U32 计数在指针前 8 B。
        const auto slot = group == WorldWeatherProjectionGroup::first ? 0x60u : 0x70u;
        WorldWeatherProjectionTable table;
        table.count = fastfile::zone::decode<std::uint32_t>(row_bytes.subspan(slot - 8u, 4));
        if (table.count != 0 && !graph.resolve(rows, row_offset + slot, table.images, failure)) {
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
        constexpr std::size_t stride = 16;
        if (index == 0xffff) {
            output.reset();
            return true;
        }
        if (index >= table.count) {
            failure = {"invalid_content", "FF25 weather volume projection index is outside its author table"};
            return false;
        }
        if (!table.images || table.images->size != std::uint64_t(table.count) * stride) {
            failure = {"dependency_unresolved", "FF25 weather volume projection table is unbound or has invalid extent"};
            return false;
        }
        return graph.asset_field(*table.images, std::size_t(index) * stride, fastfile::zone::image_kind, output, failure);
    }

    bool read_world_weather_volumes(const fastfile::PackageGraph &graph,
        fastfile::zone::View rows,
        std::size_t row_offset,
        std::uint16_t count,
        WorldWeatherPuddlePage puddle_page,
        std::vector<asset::SceneWeatherVolume> &output,
        diagnostics::Failure &failure) {
        std::optional<fastfile::zone::View> descriptors, bounds;
        if (!graph.resolve(rows, row_offset + 0x28, descriptors, failure) ||
            !graph.resolve(rows, row_offset + 0x30, bounds, failure)) {
            return false;
        }
        if (!descriptors || !bounds) {
            failure = {"dependency_unresolved", "FF25 Weather volume has an unbound descriptor or boundary table"};
            return false;
        }
        if (descriptors->size != std::size_t(count) * WorldWeatherVolumeDescriptor::bytes ||
            bounds->size != std::size_t(count) * world_weather_volume_bounds_bytes) {
            failure = {"unsupported_layout", "FF25 Weather volume descriptor or boundary has an unsupported layout"};
            return false;
        }
        fastfile::ByteSpan descriptor_bytes, bounds_bytes;
        if (!graph.bytes(*descriptors, descriptor_bytes, failure) || !graph.bytes(*bounds, bounds_bytes, failure)) {
            return false;
        }
        std::vector<asset::SceneWeatherVolume> records;
        records.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            const auto descriptor = world_weather_volume_descriptor(descriptor_bytes.subspan(
                index * WorldWeatherVolumeDescriptor::bytes, WorldWeatherVolumeDescriptor::bytes));
            asset::SceneWeatherVolume record{world_weather_volume_bounds(bounds_bytes.subspan(
                                                 index * world_weather_volume_bounds_bytes,
                                                 world_weather_volume_bounds_bytes)),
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
            if (descriptor.image_indices[1] != 0xffff) {
                record.classified_input->secondary_projection.emplace(asset::SceneWeatherVolumeSecondaryProjection{
                    descriptor.second_projection_extent, descriptor.second_projection_scale,
                    descriptor.second_projection_offset, descriptor.second_projection_border});
            }
            if (puddle_page == WorldWeatherPuddlePage::nearest_xy) {
                // MP CS8F06 %303–%327、%447–%477：+0x10 乘首图的 R、G 或 B 后进入页 0 的 B。
                const bool claims_base = (descriptor.header_word & 4u) != 0;
                asset::SceneWeatherVolumePuddleInput puddle{
                    .amount = claims_base ? descriptor.auxiliary_amounts[2] : 0.f, .claims_base = claims_base};
                if (*puddle.amount != 0.f && (descriptor.channel_mask & 8u) != 0 && descriptor.image_indices[0] != 0xffff) {
                    puddle.projection_channel = static_cast<std::uint8_t>(
                        ((descriptor.channel_mask & 2u) != 0) + ((descriptor.channel_mask & 4u) != 0));
                }
                record.puddle_input = puddle;
            } else if (puddle_page == WorldWeatherPuddlePage::spatial) {
                // SP CS09E8 %163、%356–%363、%384–%385：+0x10 乘首图的 R 或 G。
                asset::SceneWeatherVolumePuddleInput puddle{.amount = descriptor.auxiliary_amounts[2],
                    .claims_base = true, .spatial = true};
                if ((descriptor.channel_mask & 4u) != 0 && descriptor.image_indices[0] != 0xffff) {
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
        fastfile::zone::View rows,
        std::size_t row_offset,
        std::vector<asset::SceneWeatherVolume> &volumes,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        std::optional<ff::zone::View> descriptors, configurations;
        if (!graph.resolve(rows, row_offset + 0x28, descriptors, failure) ||
            !graph.resolve(rows, row_offset + 0x48, configurations, failure)) {
            return false;
        }
        constexpr auto stride = WorldWeatherVolumeDescriptor::bytes;
        if (!descriptors || descriptors->size != volumes.size() * stride ||
            !configurations || configurations->size != volumes.size() * 8) {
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
            const auto descriptor = world_weather_volume_descriptor(fields.subspan(index * stride, stride));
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
            if (!graph.asset_field(*configurations, index * 8, 256, configuration, failure)) {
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
            if (weather.size() != 168 || (ff::zone::decode<std::uint32_t>(weather.subspan(0xa0, 4)) & 0xffu) != 0xffu) {
                failure = {"unsupported_layout", "FF25 nearest wetness uses an unverified regional Weather selection mask"};
                return false;
            }
            asset::SceneWeatherVolumeNearestWetness input{.amounts = amounts};
            // CS8F06 %295–%324：+0x0c 乘首图的 R；位 1 占用 R 时改读 G。
            if (amounts[0] != 0.f && (descriptor.channel_mask & 4u) != 0 &&
                descriptor.image_indices[0] != 0xffff) {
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
        std::uint32_t slot;
        switch (world.size) {
        case 0xb370: {
            slot = 0xb358;
            break;
        }
        case 0xbeb0: {
            slot = 0xbe98;
            break;
        }
        case 0xc528: {
            slot = 0xc510;
            break;
        }
        case 0xc530: {
            slot = 0xc518;
            break;
        }
        case 0xc538: {
            slot = 0xc520;
            break;
        }
        default: {
            failure = {"unsupported_layout", "FF25 environment preset source has an unexpected World layout"};
            return false;
        }
        }
        std::optional<ff::zone::View> source;
        if (!graph.resolve(world, slot, source, failure)) {
            return false;
        }
        if (!source) {
            output.reset();
            return true;
        }
        const bool image_field = world.size == 0xc528 || world.size == 0xbeb0;
        if (source->size != (image_field ? 0x1fb68u : 0x1fb58u)) {
            failure = {"unsupported_layout", "FF25 World environment preset owner extent differs"};
            return false;
        }
        ff::ByteSpan fields;
        if (!graph.bytes(*source, fields, failure)) {
            return false;
        }
        // MP 085e2b96–085e2c55 与 SP 08462876–0846292b 使用模式 8；早期盘面在 0x4f0 后另有图像槽。
        const auto delta = image_field ? 16u : 0u;
        WorldEnvironmentPresets presets{.world_slot = slot,
            .row_count_slot = 0x4f8 + delta,
            .mode_count_slot = 0x3a0,
            .flags_slot = 0x518 + delta,
            .row_count = ff::zone::decode<std::uint32_t>(fields.subspan(0x4f8 + delta, 4)),
            .mode_count = ff::zone::decode<std::uint32_t>(fields.subspan(0x3a0, 4)),
            .flags = ff::zone::decode<std::uint16_t>(fields.subspan(0x518 + delta, 2)),
            .owner = *source};
        if (!graph.resolve(*source, 0x500 + delta, presets.rows, failure)) {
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

    bool world_weather_clock(const fastfile::PackageGraph &graph,
        fastfile::zone::View state,
        fastfile::ByteSpan fields,
        std::optional<WorldWeatherClockSource> &output,
        diagnostics::Failure &failure) {
        if (fields.size() != 440 && fields.size() != 448) {
            output.reset();
            return true;
        }
        const fastfile::LoadedZone *owner;
        if (!graph.origin(state, owner, failure)) {
            return false;
        }
        const auto compact_mp = owner->session->compact_mp_weather_state(state);
        const auto minutes_slot = compact_mp ? 0x30u : 0x38u;
        const auto end_policy_slot = compact_mp ? 0x3cu : 0x44u;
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
        std::size_t descriptor,
        std::size_t channel_index,
        asset::SceneWeatherRainInterpolation cubic_interpolation,
        std::vector<asset::SceneWeatherRainKnot> &output,
        diagnostics::Failure &failure) {
        namespace ff = fastfile;
        output.clear();
        std::optional<ff::zone::View> channels, indices, values;
        if (!graph.resolve(curve, descriptor, channels, failure)) {
            return false;
        }
        if (!channels) {
            return true;
        }
        ff::ByteSpan channel_bytes;
        if (!graph.bytes(*channels, channel_bytes, failure)) {
            return false;
        }
        constexpr std::size_t channel_bytes_per_record = 24;
        if (channel_index >= channel_bytes.size() / channel_bytes_per_record) {
            return true;
        }
        const auto offset = channel_index * channel_bytes_per_record;
        const std::size_t count = channel_bytes[offset + 8];
        if (count == 0) {
            return true;
        }
        if (!graph.resolve(*channels, offset, indices, failure) ||
            !graph.resolve(*channels, offset + 16, values, failure)) {
            return false;
        }
        if (!indices || !values) {
            return true;
        }
        ff::ByteSpan index_bytes, value_bytes;
        if (!graph.bytes(*indices, index_bytes, failure) || !graph.bytes(*values, value_bytes, failure)) {
            return false;
        }
        if (index_bytes.size() != count * 8) {
            return true;
        }
        std::vector<asset::SceneWeatherRainKnot> knots;
        knots.reserve(count);
        using Interpolation = asset::SceneWeatherRainInterpolation;
        for (std::size_t i = 0; i < count; ++i) {
            const auto knot = ff::zone::decode<std::uint32_t>(index_bytes.subspan(i * 8, 4));
            const auto kind = ff::zone::decode<std::uint32_t>(index_bytes.subspan(i * 8 + 4, 4));
            const bool segment_has_polynomial = i + 1 < count && (kind == 3 || kind == 4);
            const std::size_t bytes_needed = segment_has_polynomial ? 24 : 8;
            if ((i + 1 < count && (kind < 1 || kind > 4)) || knot > value_bytes.size() ||
                value_bytes.size() - knot < bytes_needed) {
                return true;
            }
            const auto data = value_bytes.subspan(knot, bytes_needed);
            asset::SceneWeatherRainKnot value;
            value.phase = ff::zone::decode<float>(data.subspan(0, 4));
            value.value = ff::zone::decode<float>(data.subspan(4, 4));
            if (!std::isfinite(value.phase) || !std::isfinite(value.value) ||
                (!knots.empty() && knots.back().phase >= value.phase)) {
                return true;
            }
            if (kind == 2) {
                value.interpolation = Interpolation::step;
            }
            if (segment_has_polynomial) {
                value.interpolation = cubic_interpolation;
                for (std::size_t k = 0; k < value.polynomial.size(); ++k) {
                    value.polynomial[k] = ff::zone::decode<float>(data.subspan(8 + k * 4, 4));
                    if (!std::isfinite(value.polynomial[k])) {
                        return true;
                    }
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
        // 当前 MP 0ae5dc30 读取原索引，0ae5b780 经 WeatherState +0xf0 选择 Weather。
        const auto index = ff::zone::decode<std::uint16_t>(fields.subspan(0x60, 2));
        if (index == 0x400) {
            return true;
        }
        const auto count = ff::zone::decode<std::uint16_t>(fields.subspan(0x62, 2));
        std::optional<ff::zone::View> table, selected;
        if (!graph.resolve(state, 0xf0, table, failure)) {
            return false;
        }
        if (!table || table->size != std::size_t(count) * 8 || index >= count) {
            failure = {"invalid_content", "FF25 WeatherState primary precipitation index is outside its original table"};
            return false;
        }
        if (!graph.asset_field(*table, std::size_t(index) * 8, 256, selected, failure)) {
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
        if (bytes.size() != 168) {
            failure = {"unsupported_layout", "FF25 MP primary precipitation Weather has an unsupported layout"};
            return false;
        }
        WorldPrimaryPrecipitation result{
            .index = index,
            .native_key = ff::zone::decode<std::uint64_t>(bytes.first(8)),
            .author_enabled = bytes[8] == 1,
            .mode = bytes[0x0a],
            .selection_mask = ff::zone::decode<std::uint32_t>(bytes.subspan(0xa0, 4)),
            .query_scale = ff::zone::decode<float>(bytes.subspan(0x0c, 4)),
            .value_transform = bytes[0x52],
            .channels = {},
        };
        // 0ae5b502–0ae5b55d 分别取样通道 0 和 1。0b5005ba 的额外变换由描述符 +0xa 决定。
        for (std::size_t channel = 0; channel < result.channels.size(); ++channel) {
            if (!read_world_precipitation_knots(graph,
                    *selected,
                    0x48,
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
        if (row_fields.size() != 240 || !clock.compact_mp || clock.milliseconds == 0) {
            return true;
        }
        const auto volume_count = world_weather_volume_count(row_fields);
        const auto group_count = ff::zone::decode<std::uint16_t>(row_fields.subspan(0x78, 2));
        if (volume_count == 0 || group_count == 0) {
            return true;
        }

        ff::ByteSpan state_fields;
        if (!graph.bytes(state, state_fields, failure)) {
            return false;
        }
        const auto cache_count = ff::zone::decode<std::uint16_t>(state_fields.subspan(0x62, 2));
        std::optional<ff::zone::View> cache_indices, group_indices, groups, cache, descriptors;
        if (!graph.resolve(rows, row_offset + 0x28, descriptors, failure) ||
            !graph.resolve(rows, row_offset + 0x50, cache_indices, failure) ||
            !graph.resolve(rows, row_offset + 0x80, group_indices, failure) ||
            !graph.resolve(rows, row_offset + 0x88, groups, failure) ||
            !graph.resolve(state, 0xf0, cache, failure)) {
            return false;
        }
        // MP 01ced8a3–01cedb72 读取两个按体计数的索引表和独立的 40 字节累计组。
        constexpr std::size_t group_stride = 40;
        if (!cache_indices || cache_indices->size != std::size_t(volume_count) * 2 ||
            !group_indices || group_indices->size != std::size_t(volume_count) * 2 ||
            !groups || groups->size != std::size_t(group_count) * group_stride ||
            !cache || cache->size != std::size_t(cache_count) * 8) {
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
        const float drying = 0.01f * ff::zone::decode<float>(state_fields.subspan(0x34, 4)) * seconds_per_step;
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
            const auto group_index = ff::zone::decode<std::uint16_t>(group_index_bytes.subspan(volume * 2u, 2));
            if (group_index == 0xffff) {
                continue;
            }
            const auto cache_index = ff::zone::decode<std::uint16_t>(cache_index_bytes.subspan(volume * 2u, 2));
            if (group_index >= group_count || cache_index >= cache_count) {
                failure = {"invalid_content", "FF25 regional rain index is outside its original table"};
                return false;
            }
            const auto group_offset = std::size_t(group_index) * group_stride;
            std::optional<ff::zone::View> rain_source, accumulation_source;
            if (!graph.asset_field(*cache, std::size_t(cache_index) * 8, 256, rain_source, failure) ||
                !graph.asset_field(*groups, group_offset, 256, accumulation_source, failure)) {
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
            if (rain_fields.size() != 168 || accumulation_fields.size() != 168) {
                failure = {"unsupported_layout", "FF25 regional rain uses an unverified Weather layout"};
                return false;
            }
            if (accumulation_fields[0x0a] != 1) {
                // MP 0879d091 把模式 2 写入独立帧槽。降雨只读取模式 1。
                continue;
            }
            const auto unrestricted_sample = [](ff::ByteSpan fields) {
                return (ff::zone::decode<std::uint32_t>(fields.subspan(0xa0, 4)) & 0xffu) == 0xffu &&
                    fields[0x52] != 1;
            };
            const bool rain_enabled = rain_fields[8] == 1;
            const bool accumulation_enabled = accumulation_fields[8] == 1;
            if ((rain_enabled && !unrestricted_sample(rain_fields)) ||
                (accumulation_enabled && !unrestricted_sample(accumulation_fields))) {
                failure = {"unsupported_layout", "FF25 regional rain requires an unverified curve transform or mode mask"};
                return false;
            }

            WorldWeatherRegionRain region{*rain_source, *accumulation_source, {}};
            region.rain.volume = volume;
            region.rain.cache_index = cache_index;
            region.rain.accumulation_index = group_index;
            constexpr auto descriptor_stride = WorldWeatherVolumeDescriptor::bytes;
            if (descriptor_bytes.size() == std::size_t(volume_count) * descriptor_stride) {
                const auto fields = descriptor_bytes.subspan(std::size_t(volume) * descriptor_stride, descriptor_stride);
                const auto layer_flags = ff::zone::decode<std::uint32_t>(fields.first(4)) & 7u;
                const auto first_mask = ff::zone::decode<std::uint16_t>(fields.subspan(0x2c, 2));
                const auto channel_mask = ff::zone::decode<std::uint32_t>(fields.subspan(0x28, 4));
                const auto number = [&](std::size_t offset) {
                    return ff::zone::decode<float>(fields.subspan(offset, 4));
                };
                const auto base_wetness = number(0x0c);
                const auto puddle_amount = number(0x10);
                const bool needs_first_projection = (channel_mask & 4u) != 0 && first_mask != 0xffff &&
                    base_wetness != 0.f;
                if (!needs_first_projection) {
                    auto &page = region.rain.nearest_page.emplace(
                        asset::SceneWeatherRegionRain::NearestPage{layer_flags, base_wetness, puddle_amount});
                    const auto group_mask_slot = group_offset + 0x18;
                    const auto group_mask = ff::zone::decode<std::uint64_t>(group_bytes.subspan(group_mask_slot, 8));
                    const auto border = number(0xa0);
                    // MP 087a7eb0–087a7eea：无组图像时沿原白图回退，仍使用原越界红值。
                    if (group_mask != 0 &&
                        !graph.asset_field(*groups, group_mask_slot, ff::zone::image_kind, region.precipitation_image, failure)) {
                        return false;
                    }
                    if (group_mask != 0 && !region.precipitation_image) {
                        failure = {"dependency_unresolved", "FF25 regional rain group Image is declared but unbound"};
                        return false;
                    }
                    if (region.precipitation_image || border != 1.f) {
                        page.precipitation_projection.emplace(asset::SceneWeatherRegionRain::Projection{
                            {number(0x88), number(0x8c)}, {number(0x90), number(0x94)}, {number(0x98), number(0x9c)}, border});
                        if (!page.precipitation_projection->valid()) {
                            failure = {"invalid_content", "FF25 regional rain has nonfinite precipitation projection values"};
                            return false;
                        }
                    }
                }
            }
            constexpr auto cubic = asset::SceneWeatherRainInterpolation::cubic_segment;
            if (rain_enabled &&
                !read_world_precipitation_knots(graph, *rain_source, 0x48, 0, cubic, region.rain.rain_knots, failure)) {
                return false;
            }

            const auto initial_amount = ff::zone::decode<float>(group_bytes.subspan(group_offset + 8, 4));
            const auto initial_phase = ff::zone::decode<float>(group_bytes.subspan(group_offset + 12, 4));
            const auto rate = ff::zone::decode<float>(accumulation_fields.subspan(0x0c, 4));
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
                               graph, *accumulation_source, 0x48, 0, cubic, accumulation_knots, failure)) {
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
        const WorldEnvironmentRegionLayout &layout,
        fastfile::ByteSpan &output,
        diagnostics::Failure &failure) {
        fastfile::ByteSpan owner;
        if (!graph.bytes(source.owner, owner, failure)) {
            return false;
        }
        const auto delta = source.flags_slot - 0x518;
        const auto count = fastfile::zone::decode<std::uint16_t>(owner.subspan(layout.count_slot + delta, 2));
        output = {};
        if (!count) {
            return true;
        }
        std::optional<fastfile::zone::View> table;
        if (!graph.resolve(source.owner, layout.table_slot + delta, table, failure)) {
            return false;
        }
        if (!table || table->size != std::size_t(count) * world_environment_region_bytes) {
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
        const auto delta = source.flags_slot - 0x518;
        const auto table = [&](std::uint32_t slot, std::uint32_t count, std::uint32_t stride, ff::ByteSpan &rows) {
            if (!count) {
                return true;
            }
            std::optional<ff::zone::View> reference;
            if (!graph.resolve(source.owner, slot + delta, reference, failure)) {
                return false;
            }
            if (!reference || reference->size != std::uint64_t(count) * stride) {
                failure = {"invalid_content", "FF25 environment spatial table does not match its declared count"};
                return false;
            }
            return graph.bytes(*reference, rows, failure);
        };
        // MP 01ea3d07–01ea3f56 / SP 01e79447–01e79696 按四项原盘面计数加载独立表。
        const auto cells = ff::zone::decode<std::uint16_t>(owner.subspan(0x1f982 + delta, 2));
        const auto indices = ff::zone::decode<std::uint32_t>(owner.subspan(0x1f984 + delta, 4));
        const auto shapes = ff::zone::decode<std::uint32_t>(owner.subspan(0x540 + delta, 4));
        const auto auxiliaries = ff::zone::decode<std::uint32_t>(owner.subspan(0x544 + delta, 4));
        WorldEnvironmentSpatialTables spatial;
        if (!table(0x1f988, cells, spatial.cell_bytes, spatial.cells) ||
            !table(0x1f990, indices, spatial.index_bytes, spatial.indices) ||
            !table(0x1f9a0, shapes, spatial.shape_bytes, spatial.shapes) ||
            !table(0x1f9a8, auxiliaries, spatial.auxiliary_bytes, spatial.auxiliaries)) {
            return false;
        }
        // MP 085e1087 / SP 08460d97 从同一内联网格读取单元索引。
        if (cells > 1) {
            spatial.grid = owner.subspan(0x580 + delta, 80 * 80 * 10 * spatial.index_bytes);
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
        if (!source || !(source->flags & 0x10) || source->mode_count == 0) {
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
        const auto base = fastfile::zone::decode<std::uint16_t>(owner.subspan(0x340, 2));
        if (base >= source->row_count) {
            failure = {"invalid_content", "FF25 cloud reference preset route is outside the original table"};
            return false;
        }
        const auto gain_at = [&](std::uint32_t index) {
            return fastfile::zone::decode<float>(bytes.subspan(std::size_t(index) * source->row_bytes + 0x18, 4));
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
            for (const auto &layout : world_environment_region_layouts) {
                if (!layout.ordinary_mode_8) {
                    continue;
                }
                fastfile::ByteSpan rows;
                if (!read_world_environment_regions(graph, *source, layout, rows, failure)) {
                    return false;
                }
                for (std::size_t at = 0; at < rows.size(); at += world_environment_region_bytes) {
                    const auto row = rows.subspan(at, world_environment_region_bytes);
                    // 参考帧只有第一个基态位有效，原程序仅重映射正权重的区域行。
                    if (!(fastfile::zone::decode<std::uint64_t>(row.first<8>()) & 1)) {
                        continue;
                    }
                    const auto coefficient = fastfile::zone::decode<float>(row.subspan(0x28, 4));
                    if (!std::isfinite(coefficient)) {
                        failure = {"invalid_content", "FF25 cloud regional preset coefficient is not finite"};
                        return false;
                    }
                    if (coefficient <= 0.f) {
                        continue;
                    }
                    const auto route = fastfile::zone::decode<std::uint16_t>(row.subspan(0x40, 2));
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
        WorldEnvironmentSpatialTables spatial;
        ff::ByteSpan owner, gains, global_regions, local_regions;
        if (!read_world_environment_spatial_tables(graph, *source, spatial, failure) ||
            !graph.bytes(source->owner, owner, failure) || !graph.bytes(*source->rows, gains, failure) ||
            !read_world_environment_regions(
                graph, *source, world_environment_region_layouts.front(), global_regions, failure) ||
            !read_world_environment_regions(
                graph, *source, world_environment_region_layouts.back(), local_regions, failure)) {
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
            const auto kind = row[0xd4];
            if (kind == 0) {
                for (std::size_t plane = 0; plane < shape.planes.size(); ++plane) {
                    read_vector(row, 0x30 + plane * 16, shape.planes[plane]);
                }
                read_vector(row, 0x90, shape.plane_scales);
            } else if (kind <= 3) {
                auto &sphere = shape.sphere.emplace();
                read_vector(row, 0xa8, sphere.center);
                sphere.squared_radius = read_float(row, 0xc0);
                sphere.distance_scale = read_float(row, 0xc4);
                sphere.distance_offset = read_float(row, 0xc8);
                sphere.fixed_direction = kind >= 2;
                sphere.view_direction = kind == 3;
                if (sphere.fixed_direction) {
                    read_vector(row, 0xb4, sphere.direction);
                    sphere.direction_scale = read_float(row, 0xcc);
                    sphere.direction_offset = read_float(row, 0xd0);
                }
            }
            const auto auxiliary_range = ff::zone::decode<std::uint32_t>(row.subspan(0xd8, 4));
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
                        read_vector(box, axis * 12, input.axes[axis]);
                    }
                    read_vector(box, 0x24, input.center);
                    read_vector(box, 0x30, input.half_extent);
                    read_vector(box, 0x3c, input.negative_scale);
                    read_vector(box, 0x48, input.positive_scale);
                }
            }
            result.shapes.push_back(std::move(shape));
        }
        // MP 085de693–085de6a4 / SP 0845e443–0845e454 依区域高位选择空间形状。
        const auto regions = [&](ff::ByteSpan rows, std::vector<asset::SceneCloudBlendRegion> &destination) {
            for (std::size_t offset = 0; offset < rows.size(); offset += world_environment_region_bytes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = rows.subspan(offset, world_environment_region_bytes);
                const auto flags = ff::zone::decode<std::uint64_t>(row.first<8>());
                asset::SceneCloudBlendRegion region;
                region.shape = static_cast<std::uint32_t>(flags >> 48);
                region.priority = static_cast<std::uint32_t>((flags >> 42) & 3);
                region.gain = fallback_gain;
                if (flags & 1) {
                    const auto weight = read_float(row, 0x28);
                    if (!std::isfinite(weight)) {
                        failure = {"invalid_content", "FF25 ordinary cloud spatial region weight is not finite"};
                        return false;
                    }
                    if (weight > 0.f) {
                        const auto route = ff::zone::decode<std::uint16_t>(row.subspan(0x40, 2));
                        if (route >= source->row_count || region.shape >= result.shapes.size()) {
                            failure = {"invalid_content",
                                "FF25 ordinary cloud spatial row selects an unavailable shape or preset"};
                            return false;
                        }
                        region.weight = weight;
                        region.gain = read_float(gains, std::size_t(route) * source->row_bytes + 0x18);
                    }
                }
                if (region.shape >= result.shapes.size()) {
                    region.shape = 0;
                }
                destination.push_back(region);
            }
            return true;
        };
        if (!regions(local_regions, result.local_regions) || !regions(global_regions, result.global_regions)) {
            return false;
        }
        // MP 085e1132–085e1198 / SP 08460e42–08460ea8 无条件准备首张全局表的形状。
        std::vector<bool> global_shapes(result.shapes.size());
        for (std::size_t offset = 0; offset < global_regions.size(); offset += world_environment_region_bytes) {
            const auto shape = ff::zone::decode<std::uint16_t>(global_regions.subspan(offset + 6, 2));
            if (shape >= global_shapes.size()) {
                failure = {"invalid_content", "FF25 cloud global region selects an unavailable shape"};
                return false;
            }
            global_shapes[shape] = true;
        }
        const auto delta = source->flags_slot - 0x518;
        if (!spatial.grid.empty()) {
            result.grid_extent = {80, 80, 10};
            read_vector(owner, 0x550 + delta, result.minimum);
            read_vector(owner, 0x55c + delta, result.maximum);
            for (std::size_t axis = 0; axis < 3; ++axis) {
                result.grid_origin[axis] = ff::zone::decode<std::int32_t>(owner.subspan(0x568 + delta + axis * 4, 4));
                result.grid_step[axis] = ff::zone::decode<std::int32_t>(owner.subspan(0x574 + delta + axis * 4, 4));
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
            const auto first = ff::zone::decode<std::uint32_t>(cell.first<4>());
            const auto shape_count = ff::zone::decode<std::uint16_t>(cell.subspan(4, 2));
            const auto count = ff::zone::decode<std::uint16_t>(cell.subspan(6, 2));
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
            std::uint32_t selector,
            std::uint32_t zone,
            Shape &output,
            diagnostics::Failure &failure) {
            if (source.kind == "transient_zone") {
                if (!source.zone_row || source.zone_slot != zone || selector != 0xffff || zone >= 2016 ||
                    (source.zone_row->bytes.size() != 392 && source.zone_row->bytes.size() != 400)) {
                    failure = invalid("message.world-source.transient_index_selector_or_row_differs");
                    return false;
                }
                ByteSpan draw;
                const ByteSpan row = source.zone_row->bytes;
                if (!range(row, row.size() == 400 ? 0x20 : 0x18, 56, draw, failure)) {
                    return false;
                }
                std::uint32_t vertices, lookups, tables, packed;
                if (!u32(draw, 0, vertices, failure) || !u32(draw, 4, lookups, failure) ||
                    !u32(draw, 8, tables, failure) || !u32(draw, 0x10, packed, failure)) {
                    return false;
                }
                output = {vertices, lookups, std::uint64_t(tables) * 32, packed};
                return true;
            }
            if (source.kind == "resident_shared") {
                if (!source.shared_row || !source.slot || !source.declared_slots || selector == 0xffff ||
                    *source.slot != selector || *source.slot >= *source.declared_slots ||
                    source.shared_row->bytes.size() != 40) {
                    failure = invalid("message.world-source.resident_shared_index_selector_or_row_differs");
                    return false;
                }
                const ByteSpan row = source.shared_row->bytes;
                std::uint32_t flags, lookups, vertices, bytes;
                if (!u32(row, 0xc, flags, failure)) {
                    return false;
                }
                if (std::bit_cast<std::int32_t>(flags) >= 0) {
                    failure = invalid("message.world-source.resident_shared_index_selector_or_row_differs");
                    return false;
                }
                if (!u32(row, 0x1c, lookups, failure) || !u32(row, 0x18, vertices, failure) ||
                    !u32(row, 8, bytes, failure)) {
                    return false;
                }
                const auto start = ((std::uint64_t(lookups) * 2 + 15) & ~std::uint64_t(15)) +
                    ((std::uint64_t(vertices) + 15) & ~std::uint64_t(15));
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
        if (row.size() != 40 || ugb.size() != 128) {
            operation_failure = invalid("message.world-source.index_surface_ugb_row_length_differs");
            return false;
        }
        const auto &source = snapshot.native_indices;
        std::uint16_t source_vertices, source_faces, source_tables;
        if (!u16(row, 0x18, source_vertices, operation_failure) || !u16(row, 0x14, source_faces, operation_failure) ||
            !u16(row, 0x16, source_tables, operation_failure)) {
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
        if (!u32(row, 0x10, material, operation_failure) || !u32(ugb, 0x20, ugb_vertices, operation_failure) ||
            !u32(row, 0x24, packed_offset, operation_failure) ||
            !u32(ugb, 0x40, ugb_packed_offset, operation_failure) || !u32(ugb, 0x24, packed_size, operation_failure)) {
            return false;
        }
        if (source.surface_index != mesh.surface_index || zone > UINT16_MAX || material != mesh.material_slot ||
            source.native_to_preview != std::array<std::uint32_t, 3>{0, 2, 1} || !vertices ||
            vertices != mesh.positions.size() || ugb_vertices != vertices || !faces || faces != mesh.triangles.size() ||
            !count || tables.size() != count * 32 || packed_offset != ugb_packed_offset ||
            packed.size() != packed_size || lookup.size() % 2) {
            operation_failure =
                invalid("message.world-source.packed_index_surface_counts_base_or_corner_policy_differs");
            return false;
        }
        std::uint16_t index_selector;
        std::uint32_t packed_selector, table_start, lookup_start_source;
        if (!u16(row, 0x20, index_selector, operation_failure) || !u32(ugb, 0x14, packed_selector, operation_failure) ||
            !u32(row, 8, table_start, operation_failure) || !u32(row, 4, lookup_start_source, operation_failure)) {
            return false;
        }
        Shape index_shape, packed_shape;
        if (!shape(*source.index_source, index_selector, zone, index_shape, operation_failure) ||
            !shape(*source.packed_source, packed_selector, zone, packed_shape, operation_failure)) {
            return false;
        }
        if (packed_shape.vertices != snapshot.vertex_buffer_bytes || !packed_shape.packed ||
            std::uint64_t(ugb_packed_offset) + packed.size() > *packed_shape.packed ||
            (std::uint64_t(table_start) + count) * 32 > index_shape.tables ||
            std::uint64_t(lookup_start_source) + lookup.size() / 2 > index_shape.lookups) {
            operation_failure = invalid("message.world-source.packed_index_source_array_range_is_invalid");
            return false;
        }
        for (std::size_t at = 0; at < lookup.size(); at += 2) {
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
            const auto table = tables.subspan(n * 32, 32);
            std::uint32_t fw;
            if (!u32(table, 0x10, fw, operation_failure)) {
                return false;
            }
            std::uint32_t lw;
            if (!u32(table, 0x14, lw, operation_failure)) {
                return false;
            }
            const auto face_count = std::size_t((fw >> 24) + 1);
            const auto lookup_count = std::size_t((lw >> 24) + 1);
            std::uint32_t read_46;
            if (!u32(table, 0x1c, read_46, operation_failure)) {
                return false;
            }
            const auto delta = std::size_t(read_46);
            const auto width = std::size_t(std::bit_width(lookup_count - 1));
            const bool direct = delta & 16;
            bool condition_read_52 = static_cast<bool>(face_count > 64);
            if (!condition_read_52) {
                bool condition_read_51 = static_cast<bool>(lookup_count > 192);
                if (!condition_read_51) {
                    bool condition_read_50 = static_cast<bool>((fw & 0xffffff) != face_start);
                    if (!condition_read_50) {
                        bool condition_read_49 = static_cast<bool>((lw & 0xffffff) != lookup_start);
                        if (!condition_read_49) {
                            std::uint32_t read_47;
                            if (!u32(table, 0x18, read_47, operation_failure)) {
                                return false;
                            }
                            bool condition_read_48 = static_cast<bool>(read_47 != packed_start);
                            if (!condition_read_48) {
                                condition_read_48 = static_cast<bool>(face_start + face_count > faces ||
                                    lookup_start + lookup_count > lookup.size() / 2 || delta > 31 || width > 8 ||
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
                    if (!u16(lookup, (lookup_start + std::size_t(local[corner])) * 2, read_53, operation_failure)) {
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
        if (face_start != faces || lookup_start != lookup.size() / 2) {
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
        if (row.size() != 40 || ugb.size() != 128 || bounds.size() != 24) {
            failure = invalid("message.world-source.original_row_length_differs");
            return false;
        }
        std::uint16_t count;
        std::uint32_t ugb_layers, q_at, uv_at, color_at, source_vertices;
        if (!u16(row, 0x18, count, failure) || !u32(ugb, 0x1c, ugb_layers, failure) || !u32(ugb, 0x2c, q_at, failure) ||
            !u32(ugb, 0x38, uv_at, failure) || !u32(ugb, 0x34, color_at, failure) ||
            !u32(ugb, 0x20, source_vertices, failure)) {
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
                !range_ok(uv_at, std::uint64_t(layers) * 8) || !mesh.uvs || mesh.uvs->size() != count) {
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
                    if (vertex[0][lane] != std::bit_cast<std::uint32_t>((*mesh.uvs)[n][lane])) {
                        failure = invalid("message.world-source.original_world_float2_differs_from_primary_uv");
                        return false;
                    }
                }
            }
        } else if (!unresolved(uv, uv_at) || mesh.uvs) {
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
            if (!u32(ugb, 0x44 + frame * 4, at, failure)) {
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

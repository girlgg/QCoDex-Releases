#include "content.hpp"
#include "depot.hpp"

#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::frostbite {
    namespace {
        /** @brief 消费同一 TerrainDecals 正文中的一个原始区间。 */
        bool take(View &source, std::uint64_t size, View &output, diagnostics::Failure &failure) {
            if (size > source.size()) {
                return invalid_content(failure, "Frostbite TerrainDecals field exceeds the source");
            }
            output = source.first(static_cast<std::size_t>(size));
            source = source.subspan(output.size());
            return true;
        }

        bool read_buffer(View &source,
            std::size_t body_size,
            std::uint32_t declared_padding,
            std::uint32_t bytes,
            View &output,
            diagnostics::Failure &failure) {
            const auto at = body_size - source.size();
            const auto padding = (8 - at % 8) % 8;
            View gap;
            if (padding != declared_padding || !take(source, padding, gap, failure) ||
                std::ranges::any_of(gap, [](std::uint8_t value) {
                return value != 0;
            })) {
                return invalid_content(failure, "Frostbite TerrainDecals buffer padding differs from its declaration");
            }
            return take(source, bytes, output, failure);
        }

        using RasterBounds = std::array<float, 4>;

        /** @brief 核对原始描述符中两份 XZ 边界，保留其中的 Float32 坐标。 */
        bool decal_bounds(View header, RasterBounds &bounds) {
            for (std::size_t axis = 0; axis < bounds.size(); ++axis) {
                bounds[axis] = std::bit_cast<float>(little<std::uint32_t>(header, 128 + axis * 4));
                if (!std::isfinite(bounds[axis]) ||
                    bounds[axis] != std::bit_cast<float>(little<std::uint32_t>(header, 64 + axis * 8))) {
                    return false;
                }
            }
            return bounds[0] <= bounds[2] && bounds[1] <= bounds[3];
        }

        /** @brief 读取已核验的负槽三角形 XZ 轮廓。局部索引和顶点字节数已由桶读取器核对。 */
        bool raster_record(std::size_t bucket,
            std::size_t stride,
            View header,
            View vertices,
            View indices,
            TerrainDecalRasterRecord &record) {
            record.nominal_size = std::bit_cast<float>(little<std::uint32_t>(header, 48));
            if (!std::isfinite(record.nominal_size) || record.nominal_size < 0.0f ||
                !decal_bounds(header, record.bounds)) {
                return false;
            }
            record.material_key = little<std::uint64_t>(header, 0);
            record.graph_keys = {
                little<std::uint32_t>(header, 16), little<std::uint32_t>(header, 8), little<std::uint32_t>(header, 20)};
            record.has_other_graphs = little<std::uint32_t>(header, 12) != 0 || little<std::uint32_t>(header, 24) != 0;
            // Eastwood 的第三桶 eefd3d5b 前序图记录以 Float32 XYZ 开头。这里只读取轮廓用于页覆盖判断。
            constexpr std::array<std::uint32_t, 3> mode_one_graph{0, 0xeefd3d5b, 0};
            if (bucket != 0 &&
                (bucket != 2 || record.material_key || record.graph_keys != mode_one_graph ||
                    record.has_other_graphs)) {
                return false;
            }
            const std::array<std::size_t, 2> offsets{0, bucket == 0 ? 4u : 8u};
            record.triangles.resize(indices.size() / 12);
            for (std::size_t corner = 0; corner < indices.size() / 4; ++corner) {
                const auto at = std::size_t{little<std::uint32_t>(indices, corner * 4)} * stride;
                auto &point = record.triangles[corner / 3][corner % 3];
                for (std::size_t axis = 0; axis < point.size(); ++axis) {
                    point[axis] = std::bit_cast<float>(little<std::uint32_t>(vertices, at + offsets[axis]));
                    if (!std::isfinite(point[axis]) || point[axis] < record.bounds[axis] ||
                        point[axis] > record.bounds[axis + 2]) {
                        return false;
                    }
                }
            }
            return true;
        }

        /** @brief 流送树中的一个材质或响应页，数据和行目录均借用当前只读请求的正文。 */
        struct DecalRasterNode {
            View data, directory;
            std::array<std::size_t, 4> children{};
        };

        /** @brief 根据原始树、行编码及调色板读取地表材质或响应。 */
        class DecalRaster {
        public:
            bool parse(View block, bool with_border, diagnostics::Failure &failure) {
                const auto header_size = with_border ? 40 : 36;
                View header;
                if (!take(block, header_size, header, failure)) {
                    return false;
                }
                side = little<std::uint32_t>(header, 0);
                border = with_border ? little<std::uint32_t>(header, 36) : 0;
                const auto node_count = little<std::uint32_t>(header, 24);
                const auto page_count = little<std::uint32_t>(header, 28);
                depth = little<std::uint32_t>(header, 32);
                for (std::size_t n = 0; n < bounds.size(); ++n) {
                    bounds[n] = std::bit_cast<float>(little<std::uint32_t>(header, 8 + n * 4));
                }
                if (little<std::uint32_t>(header, 4) || depth > 16 || side != (with_border ? 265u : 256u) ||
                    (with_border && border != 4) ||
                    !std::ranges::all_of(bounds,
                        [](float value) {
                    return std::isfinite(value);
                }) ||
                    !(bounds[2] > bounds[0]) || bounds[2] - bounds[0] != bounds[3] - bounds[1]) {
                    return unavailable_content(failure, "Frostbite terrain decal raster uses an unverified header");
                }
                if (node_count > block.size() / 3 || page_count > node_count) {
                    return invalid_content(failure, "Frostbite terrain decal raster counts exceed the source");
                }
                nodes.reserve(node_count);
                std::size_t root, pages = 0;
                if (!node(block, 0, with_border, root, pages, failure)) {
                    return false;
                }
                if (nodes.size() != node_count || pages != page_count) {
                    return invalid_content(failure, "Frostbite terrain decal raster counts differ from its tree");
                }
                if (!with_border) {
                    if (block.size() < 8) {
                        return invalid_content(failure, "Frostbite terrain material raster has a truncated palette");
                    }
                    const auto count = little<std::uint32_t>(block, 0);
                    if (count > 16 || block.size() != 8 + count * 4) {
                        return invalid_content(
                            failure, "Frostbite terrain material raster palette has an invalid size");
                    }
                    palette = block.subspan(4, count * 4);
                    fallback = little<std::uint32_t>(block, 4 + count * 4);
                    block = {};
                }
                return block.empty() || invalid_content(failure, "Frostbite terrain decal raster has trailing bytes");
            }

            bool covers(asset::Vec2 point) const {
                return point[0] >= bounds[0] && point[0] < bounds[2] && point[1] >= bounds[1] && point[1] < bounds[3];
            }

            bool material(asset::Vec2 point, std::uint32_t &word, diagnostics::Failure &failure) const {
                const auto grid_size = side << depth;
                const auto density = static_cast<float>(grid_size) / (bounds[2] - bounds[0]);
                std::uint32_t x = std::min(grid_size - 1, static_cast<std::uint32_t>((point[0] - bounds[0]) * density));
                std::uint32_t z = std::min(grid_size - 1, static_cast<std::uint32_t>((point[1] - bounds[1]) * density));
                auto extent = grid_size;
                std::size_t current = 0;
                while (nodes[current].children[0]) {
                    extent /= 2;
                    current = nodes[current].children[quadrant(x >= extent, z >= extent)];
                    x %= extent;
                    z %= extent;
                }
                if (nodes[current].data.empty()) {
                    word = fallback;
                    return true;
                }
                std::uint8_t index;
                const auto scale = extent / side;
                if (!sample(nodes[current], x / scale, z / scale, index, failure)) {
                    return false;
                }
                if (!contains(palette, index * 4, 4)) {
                    return invalid_content(failure, "Frostbite terrain sample exceeds its original material palette");
                }
                word = little<std::uint32_t>(palette, index * 4);
                return true;
            }

            bool response(asset::Vec2 point, float &value, diagnostics::Failure &failure) const {
                auto extent = bounds[2] - bounds[0];
                auto x = bounds[0], z = bounds[1];
                std::size_t current = 0;
                while (nodes[current].children[0]) {
                    const auto half = extent * 0.5f;
                    const bool high_x = (point[0] - x) * (2.0f / extent) >= 1.0f;
                    const bool high_z = (point[1] - z) * (2.0f / extent) >= 1.0f;
                    const auto next = nodes[current].children[quadrant(high_x, high_z)];
                    if (nodes[next].data.empty() && !nodes[next].children[0]) {
                        break;
                    }
                    current = next;
                    extent = half;
                    x += high_x ? half : 0.f;
                    z += high_z ? half : 0.f;
                }
                if (nodes[current].data.empty()) {
                    value = 1;
                    return true;
                }
                const auto step = extent / static_cast<float>(side - 2 * border - 1);
                const auto spacing = 1.f / step;
                const auto offset = static_cast<float>(border) * step;
                const auto pixel = [&](float world, float start) {
                    return static_cast<std::uint32_t>(
                        std::clamp((world - (start - offset)) * spacing, 0.f, static_cast<float>(side - 1)));
                };
                std::uint8_t nibble;
                if (!sample(nodes[current], pixel(point[0], x) & ~1u, pixel(point[1], z), nibble, failure)) {
                    return false;
                }
                value = static_cast<float>(nibble) * (1.f / 15.f);
                return true;
            }

        private:
            static std::size_t quadrant(bool x, bool z) {
                return (3 * std::size_t{z}) ^ std::size_t{x};
            }

            bool node(View &block,
                std::uint32_t level,
                bool with_border,
                std::size_t &index,
                std::size_t &pages,
                diagnostics::Failure &failure) {
                View field;
                if (level > depth || !take(block, 2, field, failure)) {
                    return invalid_content(failure, "Frostbite terrain decal raster node exceeds its declared tree");
                }
                if (field[0] > 1 || field[0] != field[1]) {
                    return unavailable_content(failure, "Frostbite terrain decal raster page has unverified flags");
                }
                DecalRasterNode entry;
                if (field[0]) {
                    if (!take(block, 4, field, failure) ||
                        !take(block, little<std::uint32_t>(field, 0), entry.data, failure) ||
                        !take(block, side * 2, entry.directory, failure)) {
                        return false;
                    }
                    std::size_t stored = 0;
                    for (std::size_t row = 0; row < entry.directory.size(); row += 2) {
                        stored += little<std::uint16_t>(entry.directory, row);
                    }
                    if (stored != entry.data.size() || entry.data.empty()) {
                        return invalid_content(
                            failure, "Frostbite terrain decal raster row lengths differ from its page");
                    }
                    ++pages;
                }
                if (!take(block, 1, field, failure)) {
                    return false;
                }
                if (field[0] > 1 || (!with_border && field[0] && !entry.data.empty())) {
                    return unavailable_content(failure, "Frostbite terrain decal raster has unverified subdivision");
                }
                index = nodes.size();
                nodes.emplace_back();
                if (field[0]) {
                    for (auto &child : entry.children) {
                        if (!node(block, level + 1, with_border, child, pages, failure)) {
                            return false;
                        }
                    }
                }
                nodes[index] = entry;
                return true;
            }

            bool sample(const DecalRasterNode &node,
                std::uint32_t x,
                std::uint32_t z,
                std::uint8_t &nibble,
                diagnostics::Failure &failure) const {
                std::size_t start = 0;
                for (std::uint32_t index = 0; index < z; ++index) {
                    start += little<std::uint16_t>(node.directory, index * 2);
                }
                auto row = node.data.subspan(start, little<std::uint16_t>(node.directory, z * 2));
                std::size_t offset = 0;
                while (!row.empty()) {
                    const auto byte = row[0];
                    std::size_t count = 1, encoded = 1;
                    if (row.size() >= 2 && row[1] == byte) {
                        if (row.size() < 3) {
                            return invalid_content(failure, "Frostbite terrain decal raster repeat is truncated");
                        }
                        count = std::size_t{row[2]} + 1;
                        encoded = 3;
                    }
                    if (x / 2 >= offset && x / 2 < offset + count) {
                        nibble = static_cast<std::uint8_t>((byte >> (4 * (x & 1))) & 15);
                    }
                    offset += count;
                    row = row.subspan(encoded);
                }
                return offset == (side + 1) / 2 ||
                    invalid_content(failure, "Frostbite terrain decal raster row has the wrong decoded width");
            }

            std::vector<DecalRasterNode> nodes;
            RasterBounds bounds{};
            View palette;
            std::uint32_t depth = 0, side = 0, border = 0, fallback = 0;
        };
    }

    bool sample_terrain_decal_materials(View streaming,
        std::span<const TerrainDecalPlacement> placements,
        std::vector<std::optional<TerrainDecalMaterialSample>> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        View field, material, response;
        if (!take(streaming, 34, field, failure)) {
            return false;
        }
        for (;;) {
            if (!take(streaming, 1, field, failure)) {
                return false;
            }
            const auto kind = field[0];
            if (kind == 255) {
                break;
            }
            View block;
            if (!take(streaming, 4, field, failure) ||
                !take(streaming, little<std::uint32_t>(field, 0), block, failure)) {
                return false;
            }
            if (kind == 7 || kind == 8) {
                auto &section = kind == 7 ? material : response;
                if (!section.empty() || block.empty()) {
                    return invalid_content(failure, "Frostbite terrain repeats a decal raster component");
                }
                section = block;
            }
        }
        if (material.empty() || response.empty()) {
            return unavailable_content(failure, "Frostbite terrain has no original material and response raster pair");
        }
        DecalRaster materials, responses;
        if (!materials.parse(material, false, failure) || !responses.parse(response, true, failure)) {
            return false;
        }
        std::vector<std::optional<TerrainDecalMaterialSample>> result(placements.size());
        for (std::size_t n = 0; n < placements.size(); ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto point = placements[n].xz;
            if (!materials.covers(point) || !responses.covers(point)) {
                continue;
            }
            auto &sample = result[n].emplace();
            if (!materials.material(point, sample.material, failure) ||
                !responses.response(point, sample.response, failure)) {
                return false;
            }
        }
        output = std::move(result);
        return true;
    }

    bool terrain_decal_quad(const TerrainDecalTemplatePlacement &source, asset::Vec2 center, TerrainDecalQuad &quad) {
        if (source.width_jitter != 0 || source.gain_jitter != 0 || !std::isfinite(source.gain) ||
            !std::isfinite(source.scale) || !std::isfinite(source.rotation_jitter) || !std::isfinite(source.width) ||
            !(source.width > 0) || !(source.scale > 0) || source.rotation_jitter < 0 || source.rotation_jitter > 1 ||
            source.flags != std::array<std::uint8_t, 4>{1, 1, 1, 0}) {
            return false;
        }
        // 26763170，143CD7BF0：量化 XZ 的 Float32 位模式决定两轮相同的整数步。
        const auto advance = [](std::uint32_t state) {
            constexpr std::uint64_t modulus = 0x7fffffffu;
            const auto part = (std::uint64_t{state ? state : 1} * 0x5e30u) % modulus;
            return static_cast<std::uint32_t>((part * 0x661fu) % modulus);
        };
        const auto seed = std::bit_cast<std::uint32_t>(center[0]) ^ (std::bit_cast<std::uint32_t>(center[1]) >> 16);
        const auto state = advance(advance(seed & 0x7fffffffu));
        const auto random = static_cast<float>(((state | 0x80u) >> 7) + 1) * 0x1p-24f;
        const auto rotation =
            static_cast<std::uint8_t>(static_cast<std::int32_t>(((random - 0.5f) * source.rotation_jitter) * 255.0f));
        // 1459FCFA0 使用已核验的单精度多项式。运算分组与源指令一致。
        const auto angle =
            static_cast<float>(rotation) * std::bit_cast<float>(0x3cc9d9b5u) + std::bit_cast<float>(0xc0490fdbu);
        const auto a2 = angle * angle;
        const auto a3 = a2 * angle;
        const auto a4 = a2 * a2;
        const auto a5 = a3 * a2;
        const auto a6 = a3 * a3;
        const auto a7 = a4 * a3;
        const auto cosine = ((a2 * std::bit_cast<float>(0xbefd9e41u) + a4 * std::bit_cast<float>(0x3d1eda81u)) +
                                a6 * std::bit_cast<float>(0xba72600cu)) +
            1.0f;
        const auto sine = ((a3 * std::bit_cast<float>(0xbe2a84b5u) + angle) + a5 * std::bit_cast<float>(0x3c0658eeu)) +
            a7 * std::bit_cast<float>(0xb92951deu);
        const auto size = source.width * source.scale;
        const auto radius = (source.width * (rotation ? std::bit_cast<float>(0x3f3504f3u) : 0.5f)) * source.scale;
        const auto gain = std::max(source.gain, 0.0f);
        if (!std::isfinite(size) || !std::isfinite(radius) || gain > 65504.0f || source.width > 65504.0f ||
            source.scale > 65504.0f) {
            return false;
        }
        const auto width = static_cast<std::uint32_t>(model::float_half(source.width)) & 0x7fffu;
        const auto scale = static_cast<std::uint32_t>(model::float_half(source.scale)) & 0x7fffu;
        const auto amplitude = static_cast<std::uint32_t>(model::float_half(gain * (255.f * (1.f / 255.f)))) & 0x7fffu;
        constexpr std::array<asset::Vec2, 4> uv{{{0, 0}, {0, 1}, {1, 1}, {1, 0}}};
        constexpr std::array<asset::Vec2, 4> other{{{-0.5f, 0.5f}, {0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}}};
        for (std::size_t n = 0; n < quad.corners.size(); ++n) {
            const auto basis = n < 2 ? 0.5f : -0.5f;
            const auto x = ((other[n][0] * sine + basis * cosine) * size) + center[0];
            const auto z = ((other[n][1] * cosine + basis * sine) * size) + center[1];
            quad.corners[n] = {
                {x, z}, uv[n], {0.f - cosine, 0.f - sine}, amplitude | (width << 16), width | (scale << 16)};
        }
        quad.query_bounds = {center[0] - radius, center[1] - radius, center[0] + radius, center[1] + radius};
        return true;
    }

    bool read_terrain_decals(ContentRead &read,
        const Body &body,
        const asset::ImageReadOptions &image_options,
        TerrainDecalSource &projection,
        asset::SceneGeometry &scene,
        diagnostics::Failure &failure) {
        const View bytes = body.bytes;
        if (bytes.size() < 24) {
            return invalid_content(failure, "Frostbite TerrainDecals header is truncated");
        }
        const auto slots = little<std::uint32_t>(bytes, 16);
        View source = bytes.subspan(20), guids;
        if (!take(source, std::uint64_t{slots} * 16, guids, failure)) {
            return false;
        }
        struct Instance {
            std::uint32_t first_index, triangles, vertex_offset, vertex_bytes;
            std::uint32_t layer;
            View fixed_header, parameters;
        };
        TerrainDecalSource original;
        original.owner = body.ref;
        for (std::size_t slot = 0; slot < std::min<std::size_t>(slots, original.layer_ids.size()); ++slot) {
            const auto id = guids.subspan(slot * 16, 16);
            std::ranges::copy(id, original.layer_ids[slot].begin());
            if (std::ranges::any_of(id, [](std::uint8_t byte) {
                return byte != 0;
            })) {
                original.declared_layers |= std::uint64_t{1} << slot;
            }
        }
        constexpr std::array<std::uint32_t, 3> strides{32, 44, 40};
        std::vector<DepotParameter> fields;
        TextureReferences textures;
        std::size_t instances = 0, native_parameters = 0, texture_references = 0;
        std::uint64_t total_triangles = 0;
        for (std::size_t bucket = 0; bucket < strides.size(); ++bucket) {
            View header;
            if (!take(source, 4, header, failure)) {
                return false;
            }
            const auto count = little<std::uint32_t>(header, 0);
            if (count > source.size() / 180) {
                return invalid_content(failure, "Frostbite TerrainDecals record count exceeds its bucket");
            }
            if (bucket && !count) {
                continue;
            }
            std::vector<Instance> records;
            records.reserve(count);
            for (std::uint32_t n = 0; n < count; ++n) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                View parameters;
                if (!take(source, 180, header, failure) ||
                    !take(source, little<std::uint32_t>(header, 176), parameters, failure)) {
                    return false;
                }
                const auto slot = little<std::uint32_t>(header, 152);
                if (slot != 65535 &&
                    (slot >= slots ||
                        std::ranges::all_of(guids.subspan(std::size_t{slot} * 16, 16), [](std::uint8_t byte) {
                    return byte == 0;
                }))) {
                    return invalid_content(failure, "Frostbite TerrainDecals record has no declared material slot");
                }
                if (!parameters.empty()) {
                    if (!depot_parameters(parameters, fields, failure)) {
                        return false;
                    }
                    native_parameters += fields.size();
                    for (const auto &parameter : fields) {
                        if (parameter.type() != depot_texture_parameter || parameter.value.empty()) {
                            continue;
                        }
                        std::array<std::uint8_t, 32> ids;
                        std::ranges::copy(parameter.value, ids.begin());
                        textures.insert(ids);
                        ++texture_references;
                    }
                }
                records.push_back({little<std::uint32_t>(header, 32),
                    little<std::uint32_t>(header, 36),
                    little<std::uint32_t>(header, 156),
                    little<std::uint32_t>(header, 160),
                    slot,
                    header,
                    parameters});
            }
            if (!take(source, 12, header, failure)) {
                return false;
            }
            const auto index_bytes = little<std::uint32_t>(header, 4);
            View vertices, indices, padding;
            if (!read_buffer(source,
                    bytes.size(),
                    little<std::uint32_t>(header, 8),
                    little<std::uint32_t>(header, 0),
                    vertices,
                    failure) ||
                !take(source, 4, padding, failure) ||
                !read_buffer(source, bytes.size(), little<std::uint32_t>(padding, 0), index_bytes, indices, failure)) {
                return false;
            }
            if (index_bytes % 4 != 0) {
                return invalid_content(failure, "Frostbite TerrainDecals has an incomplete index");
            }
            for (const auto &record : records) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto corners = std::uint64_t{record.triangles} * 3;
                const auto index_offset = std::uint64_t{record.first_index} * 4;
                if (corners * strides[bucket] != record.vertex_bytes ||
                    !contains(vertices, record.vertex_offset, record.vertex_bytes) ||
                    !contains(indices, index_offset, corners * 4)) {
                    return invalid_content(failure, "Frostbite TerrainDecals record geometry exceeds its bucket");
                }
                for (std::uint64_t index = 0; index < corners; ++index) {
                    if (little<std::uint32_t>(indices, index_offset + index * 4) >= corners) {
                        return invalid_content(failure, "Frostbite TerrainDecals index exceeds its original record");
                    }
                }
                total_triangles += record.triangles;
                if (record.layer == 65535) {
                    TerrainDecalRasterRecord candidate;
                    if (raster_record(bucket,
                            strides[bucket],
                            record.fixed_header,
                            vertices.subspan(record.vertex_offset, record.vertex_bytes),
                            indices.subspan(
                                static_cast<std::size_t>(index_offset), static_cast<std::size_t>(corners * 4)),
                            candidate)) {
                        candidate.has_parameters = !record.parameters.empty();
                        original.raster.push_back(std::move(candidate));
                    } else {
                        ++original.unavailable_raster_records;
                    }
                    continue;
                }
                if (bucket != 0 || record.layer >= 64) {
                    ++original.unavailable_projections;
                    continue;
                }
                TerrainDecalProjection candidate;
                candidate.layer = static_cast<std::uint16_t>(record.layer);
                candidate.source_record = static_cast<std::uint32_t>(&record - records.data());
                candidate.nominal_size = std::bit_cast<float>(little<std::uint32_t>(record.fixed_header, 48));
                const auto amplitude = std::bit_cast<float>(little<std::uint32_t>(record.fixed_header, 164));
                if (candidate.nominal_size < 0.0f || !std::isfinite(candidate.nominal_size) ||
                    !std::isfinite(amplitude) || !decal_bounds(record.fixed_header, candidate.bounds)) {
                    ++original.unavailable_projections;
                    continue;
                }
                bool valid = true;
                candidate.area_weight = static_cast<std::uint8_t>(std::clamp(amplitude * 127.0f, 0.0f, 255.0f));
                // 此布局的两个 Float32 源坐标已是地形 XZ。核对记录局部索引和重复写入的原始边界。
                candidate.triangles.resize(record.triangles);
                candidate.surface_vertices.resize(record.triangles);
                for (std::size_t corner = 0; corner < corners; ++corner) {
                    const auto index = little<std::uint32_t>(indices, index_offset + corner * 4);
                    original.direct_clip_vertices &= index == corner;
                    const auto at = record.vertex_offset + std::size_t{index} * strides[bucket];
                    auto &point = candidate.triangles[corner / 3][corner % 3];
                    for (std::size_t axis = 0; axis < point.size(); ++axis) {
                        point[axis] = std::bit_cast<float>(little<std::uint32_t>(vertices, at + axis * 4));
                        valid &= std::isfinite(point[axis]) && point[axis] >= candidate.bounds[axis] &&
                            point[axis] <= candidate.bounds[axis + 2];
                    }
                    auto &surface = candidate.surface_vertices[corner / 3][corner % 3];
                    surface.uv = {std::bit_cast<float>(little<std::uint32_t>(vertices, at + 16)),
                        std::bit_cast<float>(little<std::uint32_t>(vertices, at + 20))};
                    surface.coefficient = model::half_float(little<std::uint16_t>(vertices, at + 30));
                    for (std::size_t axis = 0; axis < surface.direction.size(); ++axis) {
                        surface.direction[axis] = model::half_float(little<std::uint16_t>(vertices, at + 8 + axis * 2));
                    }
                }
                if (valid) {
                    candidate.parameters.assign(record.parameters.begin(), record.parameters.end());
                    original.projected.push_back(std::move(candidate));
                } else {
                    ++original.unavailable_projections;
                }
            }
            instances += records.size();
        }
        if (!source.empty()) {
            return invalid_content(failure, "Frostbite TerrainDecals has undeclared bytes after its buckets");
        }
        // 贴花记录中显式的 TextureRef 归属本次贴花来源。图层、根参数和运行时提供方的覆盖次序另行核验。
        TextureMipReads mips;
        if (!read_texture_mips(read, body.ref, textures, image_options.native_max_edge, mips, failure)) {
            return false;
        }
        scene.diagnostics.push_back({"terrain_decal_sources",
            std::format(
                "Original TerrainDecals: {} records, {} triangles, {} native parameters; {} records with no layer slot",
                instances,
                total_triangles,
                native_parameters,
                original.raster.size() + original.unavailable_raster_records)});
        scene.diagnostics.push_back({"terrain_decal_images",
            std::format("Original TerrainDecals: native mip read for {}/{} unique textures from {} explicit references",
                mips.readable,
                textures.size(),
                texture_references)});
        for (const auto &[cause, occurrences] : mips.unavailable) {
            scene.diagnostics.push_back(
                {"terrain_decal_image_unavailable", std::format("{} textures: {}", occurrences, cause)});
        }
        projection = std::move(original);
        return true;
    }
}
